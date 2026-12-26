#include "world/props/guard_rail_system.hpp"

#include "core/constants.hpp"
#include "world/terrain/world_generator.hpp"

#include <algorithm>
#include <cmath>

namespace dg4 {

namespace {

// Slots: 0=steel, 1=dark, 2=yellow, 3=black, 4=white, 5=amber
struct MeshOut {
	std::vector<Triangle> tris;
	std::vector<int32_t> slots;

	void PushTri(int32_t slot, const Vec3d& a, const Vec3d& b, const Vec3d& c, const Vec3d& expected_n) {
		Triangle t(a, b, c, slot);
		if (Dot(Cross(b - a, c - a), expected_n) < 0.0) {
			std::swap(t.v[1], t.v[2]);
		}
		tris.push_back(t);
		slots.push_back(slot);
	}

	void PushQuad(int32_t slot, const Vec3d& p0, const Vec3d& p1, const Vec3d& p2, const Vec3d& p3, const Vec3d& expected_n) {
		PushTri(slot, p0, p1, p2, expected_n);
		PushTri(slot, p0, p2, p3, expected_n);
	}

	void AddBox(int32_t slot, double x0, double y0, double z0, double x1, double y1, double z1) {
		if (x0 > x1) std::swap(x0, x1);
		if (y0 > y1) std::swap(y0, y1);
		if (z0 > z1) std::swap(z0, z1);
		// +Z front
		PushQuad(slot, Vec3d(x0, y0, z1), Vec3d(x1, y0, z1), Vec3d(x1, y1, z1), Vec3d(x0, y1, z1), Vec3d(0, 0, 1));
		// -Z back
		PushQuad(slot, Vec3d(x1, y0, z0), Vec3d(x0, y0, z0), Vec3d(x0, y1, z0), Vec3d(x1, y1, z0), Vec3d(0, 0, -1));
		// +X right
		PushQuad(slot, Vec3d(x1, y0, z1), Vec3d(x1, y0, z0), Vec3d(x1, y1, z0), Vec3d(x1, y1, z1), Vec3d(1, 0, 0));
		// -X left
		PushQuad(slot, Vec3d(x0, y0, z0), Vec3d(x0, y0, z1), Vec3d(x0, y1, z1), Vec3d(x0, y1, z0), Vec3d(-1, 0, 0));
		// +Y top
		PushQuad(slot, Vec3d(x0, y1, z1), Vec3d(x1, y1, z1), Vec3d(x1, y1, z0), Vec3d(x0, y1, z0), Vec3d(0, 1, 0));
		// -Y bottom
		PushQuad(slot, Vec3d(x0, y0, z0), Vec3d(x1, y0, z0), Vec3d(x1, y0, z1), Vec3d(x0, y0, z1), Vec3d(0, -1, 0));
	}

	void AddStrut(int32_t slot, const Vec3d& pa, const Vec3d& pb, double half_w, double half_d) {
		const Vec3d d = SafeNormalize(pb - pa, Vec3d(0.0, 1.0, 0.0));
		const Vec3d ref = (std::abs(d.x) < 0.9) ? Vec3d(1.0, 0.0, 0.0) : Vec3d(0.0, 1.0, 0.0);
		const Vec3d u = SafeNormalize(Cross(d, ref), Vec3d(0.0, 0.0, 1.0));
		const Vec3d v = SafeNormalize(Cross(d, u), Vec3d(1.0, 0.0, 0.0));

		auto pt = [&](const Vec3d& p, double su, double sv) {
			return p + u * (su * half_w) + v * (sv * half_d);
		};
		const Vec3d a00 = pt(pa, -1, -1), a10 = pt(pa, 1, -1), a11 = pt(pa, 1, 1), a01 = pt(pa, -1, 1);
		const Vec3d b00 = pt(pb, -1, -1), b10 = pt(pb, 1, -1), b11 = pt(pb, 1, 1), b01 = pt(pb, -1, 1);
		PushQuad(slot, a00, b00, b10, a10, -v);
		PushQuad(slot, a10, b10, b11, a11,  u);
		PushQuad(slot, a11, b11, b01, a01,  v);
		PushQuad(slot, a01, b01, b00, a00, -u);
		PushQuad(slot, a00, a10, a11, a01, -d);
		PushQuad(slot, b00, b01, b11, b10,  d);
	}

	void AddExtrudedPolyZ(int32_t slot, std::vector<Vec2d> poly, double z0, double z1) {
		if (poly.size() < 3) return;
		double area = 0.0;
		for (size_t i = 0; i < poly.size(); ++i) {
			const Vec2d& p = poly[i];
			const Vec2d& q = poly[(i + 1) % poly.size()];
			area += p.x * q.y - q.x * p.y;
		}
		if (area < 0.0) std::reverse(poly.begin(), poly.end());
		for (size_t i = 1; i + 1 < poly.size(); ++i) {
			PushTri(slot,
				Vec3d(poly[0].x, poly[0].y, z1),
				Vec3d(poly[i].x, poly[i].y, z1),
				Vec3d(poly[i + 1].x, poly[i + 1].y, z1), Vec3d(0, 0, 1));
		}
		for (size_t i = 0; i < poly.size(); ++i) {
			const Vec2d& p = poly[i];
			const Vec2d& q = poly[(i + 1) % poly.size()];
			const Vec3d out_n = SafeNormalize(Vec3d(q.y - p.y, -(q.x - p.x), 0.0), Vec3d(1, 0, 0));
			PushQuad(slot, Vec3d(p.x, p.y, z0), Vec3d(q.x, q.y, z0), Vec3d(q.x, q.y, z1), Vec3d(p.x, p.y, z1), out_n);
		}
	}

	void AddExtrudedPolyX(int32_t slot, std::vector<Vec2d> poly_zy, double x0, double x1, bool face_pos_x) {
		if (poly_zy.size() < 3) return;
		const double x_face = face_pos_x ? x1 : x0;
		const Vec3d n_face(face_pos_x ? 1.0 : -1.0, 0.0, 0.0);
		for (size_t i = 1; i + 1 < poly_zy.size(); ++i) {
			PushTri(slot,
				Vec3d(x_face, poly_zy[0].y, poly_zy[0].x),
				Vec3d(x_face, poly_zy[i].y, poly_zy[i].x),
				Vec3d(x_face, poly_zy[i + 1].y, poly_zy[i + 1].x), n_face);
		}
		const Vec3d p0_ref(x0, 0.0, 0.0);
		(void)p0_ref;
		for (size_t i = 0; i < poly_zy.size(); ++i) {
			const Vec2d& p = poly_zy[i];
			const Vec2d& q = poly_zy[(i + 1) % poly_zy.size()];
			const Vec3d mid_edge(0.5 * (x0 + x1), 0.5 * (p.y + q.y), 0.5 * (p.x + q.x));
			// Approximate outward normal pointing away from polygon centroid
			double cx = 0.0, cy = 0.0;
			for (const Vec2d& v : poly_zy) { cx += v.x; cy += v.y; }
			cx /= static_cast<double>(poly_zy.size());
			cy /= static_cast<double>(poly_zy.size());
			const Vec3d e(0.0, q.y - p.y, q.x - p.x);
			Vec3d out_n = SafeNormalize(Cross(e, Vec3d(1.0, 0.0, 0.0)), Vec3d(0.0, 1.0, 0.0));
			if (Dot(out_n, mid_edge - Vec3d(mid_edge.x, cy, cx)) < 0.0) out_n = -out_n;
			PushQuad(slot,
				Vec3d(x0, p.y, p.x), Vec3d(x0, q.y, q.x),
				Vec3d(x1, q.y, q.x), Vec3d(x1, p.y, p.x), out_n);
		}
	}
};

std::vector<Vec2d> ClipHalfPlane2D(const std::vector<Vec2d>& poly, double a, double b, double c) {
	if (poly.empty()) return {};
	std::vector<Vec2d> out;
	const size_t n = poly.size();
	for (size_t i = 0; i < n; ++i) {
		const Vec2d& p = poly[i];
		const Vec2d& q = poly[(i + 1) % n];
		const double dp = a * p.x + b * p.y + c;
		const double dq = a * q.x + b * q.y + c;
		const bool pin = dp >= -1e-9;
		const bool qin = dq >= -1e-9;
		if (pin && qin) {
			out.push_back(q);
		} else if (pin && !qin) {
			const double t = dp / (dp - dq);
			out.push_back(Vec2d(p.x + t * (q.x - p.x), p.y + t * (q.y - p.y)));
		} else if (!pin && qin) {
			const double t = dp / (dp - dq);
			out.push_back(Vec2d(p.x + t * (q.x - p.x), p.y + t * (q.y - p.y)));
			out.push_back(q);
		}
	}
	return out;
}

} // namespace

void GuardRailSystem::RegisterMaterials(RenderScene& scene) {
	Material steel;
	steel.ambient = Vec3f(0.22f, 0.24f, 0.27f);
	steel.diffuse = Vec3f(0.56f, 0.59f, 0.64f);
	steel.specular = Vec3f(0.65f, 0.68f, 0.72f);
	steel.specular_exp = 48.0f;
	steel.alpha = 1.0f;
	mtl_steel_ = scene.RegisterMaterial("rail_steel", steel);

	Material dark;
	dark.ambient = Vec3f(0.08f, 0.09f, 0.11f);
	dark.diffuse = Vec3f(0.20f, 0.22f, 0.25f);
	dark.specular = Vec3f(0.38f, 0.40f, 0.44f);
	dark.specular_exp = 32.0f;
	dark.alpha = 1.0f;
	mtl_dark_ = scene.RegisterMaterial("rail_dark", dark);

	Material yellow;
	yellow.ambient = Vec3f(0.38f, 0.30f, 0.04f);
	yellow.diffuse = Vec3f(0.96f, 0.78f, 0.06f);
	yellow.specular = Vec3f(0.30f, 0.26f, 0.16f);
	yellow.specular_exp = 28.0f;
	yellow.alpha = 1.0f;
	mtl_yellow_ = scene.RegisterMaterial("rail_yellow", yellow);

	Material black;
	black.ambient = Vec3f(0.03f, 0.03f, 0.03f);
	black.diffuse = Vec3f(0.09f, 0.09f, 0.10f);
	black.specular = Vec3f(0.18f, 0.18f, 0.20f);
	black.specular_exp = 20.0f;
	black.alpha = 1.0f;
	mtl_black_ = scene.RegisterMaterial("rail_black", black);

	Material white;
	white.ambient = Vec3f(0.42f, 0.43f, 0.45f);
	white.diffuse = Vec3f(0.94f, 0.95f, 0.97f);
	white.specular = Vec3f(0.60f, 0.62f, 0.65f);
	white.specular_exp = 48.0f;
	white.alpha = 1.0f;
	mtl_white_ = scene.RegisterMaterial("rail_white", white);

	Material amber;
	amber.ambient = Vec3f(0.82f, 0.42f, 0.04f);
	amber.diffuse = Vec3f(1.00f, 0.58f, 0.05f);
	amber.specular = Vec3f(0.92f, 0.78f, 0.42f);
	amber.specular_exp = 96.0f;
	amber.alpha = 1.0f;
	mtl_amber_ = scene.RegisterMaterial("rail_amber", amber);
}

void GuardRailSystem::Clear() {
	right_tris_.clear();
	left_tris_.clear();
	blocking_obstacles_2d_.clear();
	colliders_3d_.clear();
}

void GuardRailSystem::BuildSingleSide(std::vector<TaggedTri>& out, double sign_dir, double sign_x, double ground_y) {
	// sign_dir = +1.0 for Right end, -1.0 for Left end
	const double x_start = sign_x + sign_dir * kLeg1StartOffsetX;
	const double x_turn  = sign_x + sign_dir * kLeg1EndOffsetX;
	const double x_min   = std::min(x_start, x_turn);
	const double x_max   = std::max(x_start, x_turn);
	const double z1 = kLeg1Z;
	const double z2 = kLeg2EndZ;
	const double y0 = ground_y;
	const double h  = kRailHeight;

	MeshOut m;

	// ---- Leg 1: Longitudinal rear shoulder rail along X (behind traffic cones) ----
	constexpr int kLeg1Posts = 6;
	for (int i = 0; i < kLeg1Posts; ++i) {
		const double t = static_cast<double>(i) / static_cast<double>(kLeg1Posts - 1);
		const double px = x_start + (x_turn - x_start) * t;
		const bool is_corner = (i == kLeg1Posts - 1);
		const double pw = is_corner ? 0.34 : 0.16;
		const double pd = is_corner ? 0.34 : 0.16;
		// Concrete/steel base footpad
		m.AddBox(1, px - (pw + 0.16), y0, z1 - (pd + 0.16), px + (pw + 0.16), y0 + 0.18, z1 + (pd + 0.16));
		// Vertical steel post
		m.AddBox(is_corner ? 1 : 0, px - pw, y0 + 0.18, z1 - pd, px + pw, y0 + h, z1 + pd);
		// Reflective white band on intermediate posts
		if (!is_corner) {
			m.AddBox(4, px - pw - 0.015, y0 + 2.15, z1 - pd - 0.015, px + pw + 0.015, y0 + 2.40, z1 + pd + 0.015);
		}
	}

	// Lower corrugated 3-ridge W-beam rail along Leg 1 (y in [1.15, 2.05])
	{
		const double y_lo = y0 + 1.15, y_hi = y0 + 2.05;
		const double z_back = z1 + 0.15;
		// Backing spine + 3 horizontal protruding corrugation ribs
		m.AddBox(0, x_min, y_lo, z_back, x_max, y_hi, z_back + 0.10);
		m.AddBox(0, x_min, y_lo + 0.04, z_back + 0.10, x_max, y_lo + 0.24, z_back + 0.20);
		m.AddBox(0, x_min, y_lo + 0.35, z_back + 0.10, x_max, y_lo + 0.55, z_back + 0.18);
		m.AddBox(0, x_min, y_lo + 0.66, z_back + 0.10, x_max, y_lo + 0.86, z_back + 0.20);
	}

	// Upper hazard barricade beam along Leg 1 (y in [2.55, 3.50]) + diagonal yellow/black stripes on +Z face
	{
		const double by0 = y0 + 2.55, by1 = y0 + 3.50;
		m.AddBox(1, x_min, by0, z1 - 0.18, x_max, by1, z1 + 0.24);
		constexpr double kStripeW = 0.72;
		const double rx0 = x_min + 0.10, rx1 = x_max - 0.10;
		const double ry0 = by0 + 0.06, ry1 = by1 - 0.06;
		const int k_min = static_cast<int>(std::floor((rx0 - 0.75 * ry1) / kStripeW)) - 1;
		const int k_max = static_cast<int>(std::ceil((rx1 - 0.75 * ry0) / kStripeW)) + 1;
		for (int k = k_min; k <= k_max; ++k) {
			std::vector<Vec2d> poly = { { rx0, ry0 }, { rx1, ry0 }, { rx1, ry1 }, { rx0, ry1 } };
			poly = ClipHalfPlane2D(poly,  1.0, -0.75, -k * kStripeW);
			poly = ClipHalfPlane2D(poly, -1.0,  0.75,  (k + 1) * kStripeW);
			if (poly.size() >= 3) {
				const int32_t slot = ((k & 1) == 0) ? 2 : 3;
				m.AddExtrudedPolyZ(slot, poly, z1 + 0.24, z1 + 0.31);
			}
		}
		// Top dark cap rail across Leg 1
		m.AddBox(1, x_min - 0.06, y0 + 3.50, z1 - 0.22, x_max + 0.34, y0 + h, z1 + 0.32);
	}

	// ---- Leg 2: Transverse road-blocking rail turning 90 degrees across road (z in [-4.4, +2.35]) ----
	const double z_posts[4] = { z1, -2.15, 0.10, z2 };
	for (int i = 1; i < 4; ++i) {
		const double pz = z_posts[i];
		const bool is_front = (i == 3);
		const double pw = is_front ? 0.32 : 0.24;
		const double pd = is_front ? 0.32 : 0.24;
		m.AddBox(1, x_turn - (pw + 0.16), y0, pz - (pd + 0.16), x_turn + (pw + 0.16), y0 + 0.18, pz + (pd + 0.16));
		m.AddBox(1, x_turn - pw, y0 + 0.18, pz - pd, x_turn + pw, y0 + h, pz + pd);
		// Reflective collar band
		m.AddBox(4, x_turn - pw - 0.015, y0 + 2.15, pz - pd - 0.015, x_turn + pw + 0.015, y0 + 2.40, pz + pd + 0.015);
	}

	// Lower corrugated 3-ridge W-beam rail along Leg 2 (facing toward the approaching player)
	{
		const double y_lo = y0 + 1.15, y_hi = y0 + 2.05;
		const double x_face = x_turn - sign_dir * 0.24;
		const double x_outer = x_turn - sign_dir * 0.34;
		const double x_rib = x_turn - sign_dir * 0.44;
		m.AddBox(0, x_face, y_lo, z1 - 0.24, x_outer, y_hi, z2 + 0.24);
		m.AddBox(0, x_outer, y_lo + 0.04, z1 - 0.24, x_rib, y_lo + 0.24, z2 + 0.24);
		m.AddBox(0, x_outer, y_lo + 0.35, z1 - 0.24, x_rib, y_lo + 0.55, z2 + 0.24);
		m.AddBox(0, x_outer, y_lo + 0.66, z1 - 0.24, x_rib, y_lo + 0.86, z2 + 0.24);
	}

	// Upper hazard barricade beam along Leg 2 + diagonal yellow/black stripes on approach face
	{
		const double by0 = y0 + 2.55, by1 = y0 + 3.50;
		const double bx0 = x_turn - 0.34, bx1 = x_turn + 0.34;
		m.AddBox(1, bx0, by0, z1 - 0.28, bx1, by1, z2 + 0.28);

		const bool face_pos_x = (sign_dir < 0.0); // left end barrier faces +X; right end faces -X
		const double sx0 = face_pos_x ? bx1 : (bx0 - 0.07);
		const double sx1 = face_pos_x ? (bx1 + 0.07) : bx0;
		constexpr double kStripeW = 0.68;
		const double rz0 = z1 - 0.16, rz1 = z2 + 0.16;
		const double ry0 = by0 + 0.06, ry1 = by1 - 0.06;
		const int k_min = static_cast<int>(std::floor((rz0 - 0.75 * ry1) / kStripeW)) - 1;
		const int k_max = static_cast<int>(std::ceil((rz1 - 0.75 * ry0) / kStripeW)) + 1;
		for (int k = k_min; k <= k_max; ++k) {
			std::vector<Vec2d> poly = { { rz0, ry0 }, { rz1, ry0 }, { rz1, ry1 }, { rz0, ry1 } };
			poly = ClipHalfPlane2D(poly,  1.0, -0.75, -k * kStripeW);
			poly = ClipHalfPlane2D(poly, -1.0,  0.75,  (k + 1) * kStripeW);
			if (poly.size() >= 3) {
				const int32_t slot = ((k & 1) == 0) ? 2 : 3;
				m.AddExtrudedPolyX(slot, poly, sx0, sx1, face_pos_x);
			}
		}

		// Heavy dark steel top cap rail along Leg 2 (mitred flush into Leg 1 cap at corner)
		m.AddBox(1, x_turn - 0.42, y0 + 3.50, z1 - 0.34, x_turn + 0.42, y0 + h, z2 + 0.36);

		// Also add crisp yellow/black chevron bumper strip across the road-lane front cap (+Z face)
		m.AddBox(2, x_turn - 0.32, by0 + 0.08, z2 + 0.28, x_turn + 0.32, by1 - 0.08, z2 + 0.34);
		m.AddBox(3, x_turn - 0.32, by0 + 0.32, z2 + 0.34, x_turn + 0.32, by0 + 0.56, z2 + 0.38);
	}

	// Diagonal steel braces on the far side of Leg 2 (pointing away from oncoming traffic)
	for (double bz : { -2.15, 0.10 }) {
		m.AddStrut(1,
			Vec3d(x_turn + sign_dir * 0.22, y0 + 2.85, bz),
			Vec3d(x_turn + sign_dir * 1.35, y0 + 0.12, bz),
			0.09, 0.09);
		m.AddBox(1,
			x_turn + sign_dir * 1.15, y0, bz - 0.20,
			x_turn + sign_dir * 1.55, y0 + 0.18, bz + 0.20);
	}

	// Glowing amber warning beacon caps on the 90-degree corner bollard and front curb bollard
	for (double bz : { z1, z2 }) {
		m.AddBox(1, x_turn - 0.26, y0 + h, bz - 0.26, x_turn + 0.26, y0 + h + 0.14, bz + 0.26);
		m.AddBox(5, x_turn - 0.19, y0 + h + 0.14, bz - 0.19, x_turn + 0.19, y0 + h + 0.52, bz + 0.19);
		m.AddBox(1, x_turn - 0.22, y0 + h + 0.52, bz - 0.22, x_turn + 0.22, y0 + h + 0.60, bz + 0.22);
	}

	// Extra mid-leg reflective warning panel facing straight at approaching Pod (on +Z side of Leg 1? No, right beside turn)
	out.clear();
	out.reserve(m.tris.size());
	for (size_t i = 0; i < m.tris.size(); ++i) {
		out.push_back({ m.tris[i], m.slots[i] });
	}
}

void GuardRailSystem::SpawnDefaultBoundaryGuardRails(double ground_y) {
	Clear();
	const double left_sign_x  = (static_cast<double>(DiggingGame2WorldGenerator::kWorldMinX - 1) + 0.5) * constants::kBlockWidth;
	const double right_sign_x = (static_cast<double>(DiggingGame2WorldGenerator::kWorldMaxX + 1) + 0.5) * constants::kBlockWidth;

	BuildSingleSide(right_tris_,  1.0, right_sign_x, ground_y);
	BuildSingleSide(left_tris_,  -1.0, left_sign_x,  ground_y);

	const double right_turn = right_sign_x + kLeg1EndOffsetX;
	const double left_turn  = left_sign_x - kLeg1EndOffsetX;

	right_min_x_ = right_sign_x + kLeg1StartOffsetX - 0.5;
	right_max_x_ = right_turn + 1.8;
	left_min_x_  = left_turn - 1.8;
	left_max_x_  = left_sign_x - kLeg1StartOffsetX + 0.5;
	min_y_ = ground_y;
	max_y_ = ground_y + kRailHeight + 0.7;

	// 2D indestructible blocking obstacles for Leg 2 (forces player to fly over!)
	blocking_obstacles_2d_.push_back({ Vec2d(right_turn - 0.55, ground_y), Vec2d(right_turn + 0.55, ground_y + kRailHeight) });
	blocking_obstacles_2d_.push_back({ Vec2d(left_turn  - 0.55, ground_y), Vec2d(left_turn  + 0.55, ground_y + kRailHeight) });

	// 3D AABB colliders for both Leg 1 & Leg 2 on both sides (for 3D traffic cone bounces)
	colliders_3d_.push_back({ Vec3d(right_sign_x + kLeg1StartOffsetX - 0.2, ground_y, -4.75), Vec3d(right_turn + 0.55, ground_y + kRailHeight + 0.05, -4.05) });
	colliders_3d_.push_back({ Vec3d(right_turn - 0.55, ground_y, -4.75), Vec3d(right_turn + 0.55, ground_y + kRailHeight + 0.05, 2.65) });
	colliders_3d_.push_back({ Vec3d(left_turn - 0.55, ground_y, -4.75), Vec3d(left_sign_x - kLeg1StartOffsetX + 0.2, ground_y + kRailHeight + 0.05, -4.05) });
	colliders_3d_.push_back({ Vec3d(left_turn - 0.55, ground_y, -4.75), Vec3d(left_turn + 0.55, ground_y + kRailHeight + 0.05, 2.65) });
}

void GuardRailSystem::EmitTriangles(std::vector<Triangle>& dst, const XYBounds& visible) const {
	constexpr double kCullMargin = 12.0;
	if (visible.y_max < min_y_ - kCullMargin || visible.y_min > max_y_ + kCullMargin) {
		return;
	}
	const int32_t slot_mtls[6] = { mtl_steel_, mtl_dark_, mtl_yellow_, mtl_black_, mtl_white_, mtl_amber_ };
	auto emit_side = [&](const std::vector<TaggedTri>& tris, double mn_x, double mx_x) {
		if (tris.empty() || visible.x_max < mn_x - kCullMargin || visible.x_min > mx_x + kCullMargin) {
			return;
		}
		for (const TaggedTri& tt : tris) {
			Triangle t = tt.tri;
			t.material_id = slot_mtls[tt.slot];
			dst.push_back(t);
		}
	};
	emit_side(right_tris_, right_min_x_, right_max_x_);
	emit_side(left_tris_, left_min_x_, left_max_x_);
}

} // namespace dg4
