#include "world/props/traffic_cone_system.hpp"

#include "core/constants.hpp"
#include "world/pod/pod.hpp"
#include "world/terrain/world_generator.hpp"

#include <algorithm>
#include <cmath>

namespace dg4 {

namespace {

constexpr int kSegs = 16;
constexpr double kSlabHalfZ = constants::kBlockDepth * 0.5; // 2.5
constexpr double kRearShelfMinZ = -36.0;
constexpr double kConeRestitutionWorld = 0.32;
constexpr double kConeRestitutionCone  = 0.35;
constexpr double kConeRestitutionPod   = 0.48;
constexpr double kConeFrictionCone     = 0.40;
constexpr double kConeFrictionPod      = 0.35;
constexpr double kFrictionRubber       = 0.65;
constexpr double kFrictionPvc          = 0.38;

void EnsureOutwardTri(Triangle& t, const Vec3d& expected_normal) {
	const Vec3d g = Cross(t.v[1] - t.v[0], t.v[2] - t.v[0]);
	if (Dot(g, expected_normal) < 0.0) {
		std::swap(t.v[1], t.v[2]);
		std::swap(t.uv[1], t.uv[2]);
		std::swap(t.n[1], t.n[2]);
	}
}

void PushQuad(std::vector<Triangle>& tris, std::vector<int32_t>& slots, int32_t slot,
	const Vec3d& p0, const Vec3d& p1, const Vec3d& p2, const Vec3d& p3,
	const Vec3d& expected_n, bool smooth = false,
	const Vec3d& n0 = Vec3d(0), const Vec3d& n1 = Vec3d(0),
	const Vec3d& n2 = Vec3d(0), const Vec3d& n3 = Vec3d(0)) {
	Triangle t0(p0, p1, p2, slot);
	Triangle t1(p0, p2, p3, slot);
	if (smooth) {
		t0.SetNormals(n0, n1, n2);
		t1.SetNormals(n0, n2, n3);
	}
	EnsureOutwardTri(t0, expected_n);
	EnsureOutwardTri(t1, expected_n);
	tris.push_back(t0);
	slots.push_back(slot);
	tris.push_back(t1);
	slots.push_back(slot);
}

void PushRingY(std::vector<Triangle>& tris, std::vector<int32_t>& slots, int32_t slot,
	double y0, double y1, double r0, double r1, bool outward = true) {
	const double dy = y1 - y0;
	const double dr = r0 - r1;
	const double sign = outward ? 1.0 : -1.0;
	for (int i = 0; i < kSegs; ++i) {
		const double a0 = constants::kTwoPi * static_cast<double>(i) / kSegs;
		const double a1 = constants::kTwoPi * static_cast<double>(i + 1) / kSegs;
		const double c0 = std::cos(a0), s0 = std::sin(a0);
		const double c1 = std::cos(a1), s1 = std::sin(a1);
		const Vec3d p00(r0 * c0, y0, -r0 * s0);
		const Vec3d p10(r0 * c1, y0, -r0 * s1);
		const Vec3d p11(r1 * c1, y1, -r1 * s1);
		const Vec3d p01(r1 * c0, y1, -r1 * s0);
		const Vec3d n0 = SafeNormalize(Vec3d(c0 * dy * sign, dr * sign, -s0 * dy * sign), Vec3d(c0, 0.0, -s0));
		const Vec3d n1 = SafeNormalize(Vec3d(c1 * dy * sign, dr * sign, -s1 * dy * sign), Vec3d(c1, 0.0, -s1));
		const Vec3d nmid = SafeNormalize(n0 + n1, n0);
		PushQuad(tris, slots, slot, p00, p10, p11, p01, nmid, true, n0, n1, n1, n0);
	}
}

void PushAnnulusY(std::vector<Triangle>& tris, std::vector<int32_t>& slots, int32_t slot,
	double y, double r_inner, double r_outer, bool face_up) {
	const Vec3d n(0.0, face_up ? 1.0 : -1.0, 0.0);
	for (int i = 0; i < kSegs; ++i) {
		const double a0 = constants::kTwoPi * static_cast<double>(i) / kSegs;
		const double a1 = constants::kTwoPi * static_cast<double>(i + 1) / kSegs;
		const double c0 = std::cos(a0), s0 = std::sin(a0);
		const double c1 = std::cos(a1), s1 = std::sin(a1);
		const Vec3d pi0(r_inner * c0, y, -r_inner * s0);
		const Vec3d pi1(r_inner * c1, y, -r_inner * s1);
		const Vec3d po1(r_outer * c1, y, -r_outer * s1);
		const Vec3d po0(r_outer * c0, y, -r_outer * s0);
		PushQuad(tris, slots, slot, pi0, po0, po1, pi1, n, true, n, n, n, n);
	}
}

struct ClosestSegResult {
	double s = 0.0;
	double t = 0.0;
	Vec3d p1;
	Vec3d p2;
};

// Exact closest points between two 3D line segments [a1, b1] and [a2, b2].
ClosestSegResult ClosestPointsSegments(const Vec3d& a1, const Vec3d& b1, const Vec3d& a2, const Vec3d& b2) {
	const Vec3d d1 = b1 - a1;
	const Vec3d d2 = b2 - a2;
	const Vec3d r = a1 - a2;
	const double a = Dot(d1, d1);
	const double e = Dot(d2, d2);
	const double f = Dot(d2, r);
	constexpr double kEps = 1e-10;
	double s = 0.0, t = 0.0;
	if (a <= kEps && e <= kEps) {
		s = t = 0.0;
	} else if (a <= kEps) {
		s = 0.0;
		t = Clamp(f / e, 0.0, 1.0);
	} else {
		const double c = Dot(d1, r);
		if (e <= kEps) {
			t = 0.0;
			s = Clamp(-c / a, 0.0, 1.0);
		} else {
			const double b = Dot(d1, d2);
			const double denom = a * e - b * b;
			s = (denom != 0.0) ? Clamp((b * f - c * e) / denom, 0.0, 1.0) : 0.0;
			t = (b * s + f) / e;
			if (t < 0.0) {
				t = 0.0;
				s = Clamp(-c / a, 0.0, 1.0);
			} else if (t > 1.0) {
				t = 1.0;
				s = Clamp((b - c) / a, 0.0, 1.0);
			}
		}
	}
	return ClosestSegResult{ s, t, a1 + d1 * s, a2 + d2 * t };
}

Vec3d ClosestPointOnSegment(const Vec3d& p, const Vec3d& a, const Vec3d& b, double* out_t = nullptr) {
	const Vec3d ab = b - a;
	const double len_sq = Dot(ab, ab);
	double t = (len_sq > 1e-12) ? Clamp(Dot(p - a, ab) / len_sq, 0.0, 1.0) : 0.0;
	if (out_t) *out_t = t;
	return a + ab * t;
}

bool PointVsAabbPenetration(const Vec3d& p, double radius,
	const Vec3d& bmin, const Vec3d& bmax, Vec3d& out_n, double& out_pen, Vec3d& out_cp) {
	const Vec3d closest(
		Clamp(p.x, bmin.x, bmax.x),
		Clamp(p.y, bmin.y, bmax.y),
		Clamp(p.z, bmin.z, bmax.z)
	);
	const Vec3d diff = p - closest;
	const double dist_sq = Dot(diff, diff);
	if (dist_sq > radius * radius) return false;

	if (dist_sq > 1e-12) {
		const double dist = std::sqrt(dist_sq);
		out_n = diff / dist;
		out_pen = radius - dist;
		out_cp = closest;
		return true;
	}

	// Point lies strictly inside box: push out through nearest face
	const double dx0 = p.x - bmin.x;
	const double dx1 = bmax.x - p.x;
	const double dy0 = p.y - bmin.y;
	const double dy1 = bmax.y - p.y;
	const double dz0 = p.z - bmin.z;
	const double dz1 = bmax.z - p.z;
	double min_d = dy1;
	out_n = Vec3d(0.0, 1.0, 0.0);
	out_cp = Vec3d(p.x, bmax.y, p.z);
	if (dx0 < min_d) { min_d = dx0; out_n = Vec3d(-1.0, 0.0, 0.0); out_cp = Vec3d(bmin.x, p.y, p.z); }
	if (dx1 < min_d) { min_d = dx1; out_n = Vec3d( 1.0, 0.0, 0.0); out_cp = Vec3d(bmax.x, p.y, p.z); }
	if (dy0 < min_d) { min_d = dy0; out_n = Vec3d( 0.0, -1.0, 0.0); out_cp = Vec3d(p.x, bmin.y, p.z); }
	if (dz0 < min_d) { min_d = dz0; out_n = Vec3d( 0.0, 0.0, -1.0); out_cp = Vec3d(p.x, p.y, bmin.z); }
	if (dz1 < min_d) { min_d = dz1; out_n = Vec3d( 0.0, 0.0, 1.0); out_cp = Vec3d(p.x, p.y, bmax.z); }
	out_pen = min_d + radius;
	return true;
}

void BuildTangentBasis(const Vec3d& n, Vec3d& t1, Vec3d& t2) {
	const Vec3d ref = (std::abs(n.y) < 0.9) ? Vec3d(0.0, 1.0, 0.0) : Vec3d(1.0, 0.0, 0.0);
	t1 = SafeNormalize(Cross(ref, n), Vec3d(1.0, 0.0, 0.0));
	t2 = Cross(n, t1);
}

struct Contact {
	int idx_a = 0;
	int idx_b = -1; // -1 static world/sign, -2 Pod
	Vec3d point{ 0.0, 0.0, 0.0 };
	Vec3d normal{ 0.0, 1.0, 0.0 }; // points from B to A
	Vec3d ref_vel{ 0.0, 0.0, 0.0 };
	double penetration = 0.0;
	double restitution = kConeRestitutionWorld;
	double friction = 0.5;
	double accum_n = 0.0;
	double accum_t1 = 0.0;
	double accum_t2 = 0.0;
	Vec3d t1{ 1.0, 0.0, 0.0 };
	Vec3d t2{ 0.0, 0.0, 1.0 };
};

struct DangerSignCollider {
	Vec3d bmin;
	Vec3d bmax;
};

struct PodCollider {
	Vec3d pos;
	Vec3d vel;
	double omega_z = 0.0;
	Quatd rot;
	Vec3d cap_a;
	Vec3d cap_b;
	double cap_r = 1.5;
	bool has_drill = false;
	Vec3d drill_a;
	Vec3d drill_b;
	double drill_ra = 1.32;
	double drill_rb = 0.18;
	Vec3d track_center_local{ 0.0, -1.535, 0.0 };
	Vec3d track_half_local{ 1.55, 0.385, 1.55 };

	Vec3d VelocityAt(const Vec3d& world_pt) const {
		return vel + Cross(Vec3d(0.0, 0.0, omega_z), world_pt - pos);
	}
};

PodCollider BuildPodCollider(const Pod& pod) {
	PodCollider pc;
	pc.pos = pod.Body().position;
	pc.vel = pod.Body().velocity;
	pc.omega_z = pod.Body().omega;
	pc.rot = (Quatd::FromAxisAngle(Vec3d(0.0, 0.0, 1.0), pod.Body().theta) *
	          Quatd::FromAxisAngle(Vec3d(0.0, -1.0, 0.0), pod.FacingYaw())).Normalized();
	pc.cap_r = pod.Stats().body_radius;
	pc.cap_a = pc.pos + Vec3d(0.0, 0.0, -1.10);
	pc.cap_b = pc.pos + Vec3d(0.0, 0.0,  1.10);

	const double fold = pod.DrillFoldState();
	if (std::abs(fold) > 0.05) {
		pc.has_drill = true;
		const double reach = 1.55 * std::abs(fold);
		const Vec3d local_axis = (fold >= 0.0) ? Vec3d(1.0, 0.0, 0.0) : Vec3d(0.0, -1.0, 0.0);
		pc.drill_a = pc.pos + pc.rot.RotateVec(local_axis * 1.35);
		pc.drill_b = pc.pos + pc.rot.RotateVec(local_axis * (1.35 + reach));
		pc.drill_ra = 1.30;
		pc.drill_rb = 0.18;
	}
	return pc;
}

} // namespace

TrafficConeSystem::TrafficConeSystem() {
	BuildMeshAndInertia();
	BuildSupportPoints();
}

void TrafficConeSystem::BuildMeshAndInertia() {
	// Analytical center of mass & principal inertia (origin shifted to CoM)
	constexpr double s = 2.0 * kBaseHalf;
	constexpr double hb = kBaseHeight;
	constexpr double hc = kTotalHeight - kBaseHeight;
	constexpr double y_base_com = hb * 0.5;
	constexpr double y_cone_com = hb + hc * (kConeRBot + 2.0 * kConeRTop) / (3.0 * (kConeRBot + kConeRTop));
	constexpr double total_mass = kBaseMass + kConeMass;
	com_height_ = (kBaseMass * y_base_com + kConeMass * y_cone_com) / total_mass;

	// Base cuboid inertia about its own CoM, shifted to combined CoM via parallel-axis theorem
	const double db = y_base_com - com_height_;
	double i_y = kBaseMass * (s * s + s * s) / 12.0;
	double i_xz = kBaseMass * (s * s + hb * hb) / 12.0 + kBaseMass * db * db;

	// Hollow thin-shell frustum inertia via 128-slice midpoint quadrature
	constexpr int kSlices = 128;
	double area_sum = 0.0;
	double iy_geom = 0.0;
	double ixz_geom = 0.0;
	for (int i = 0; i < kSlices; ++i) {
		const double u = (static_cast<double>(i) + 0.5) / kSlices;
		const double r = kConeRBot + (kConeRTop - kConeRBot) * u;
		const double y = hb + hc * u;
		const double dy = y - com_height_;
		const double w = r; // ds * 2*pi cancels in normalization
		area_sum += w;
		iy_geom += w * r * r;
		ixz_geom += w * (0.5 * r * r + dy * dy);
	}
	i_y += kConeMass * (iy_geom / area_sum);
	i_xz += kConeMass * (ixz_geom / area_sum);
	inertia_local_ = Vec3d(i_xz, i_y, i_xz);

	// Procedural genuine 3D traffic cone mesh (shifted so y=0 is CoM)
	local_tris_.clear();
	tri_slots_.clear();
	const double oy = -com_height_;

	// 1. Stepped/beveled square weighted rubber base (slot 0 = rubber)
	constexpr double b0 = kBaseHalf;
	constexpr double b1 = kBaseHalf - 0.08;
	const double y_b0 = oy;
	const double y_b1 = oy + 0.14;
	const double y_b2 = oy + hb;
	// Bottom face
	PushQuad(local_tris_, tri_slots_, 0,
		Vec3d(-b0, y_b0, -b0), Vec3d(b0, y_b0, -b0), Vec3d(b0, y_b0, b0), Vec3d(-b0, y_b0, b0),
		Vec3d(0.0, -1.0, 0.0));
	// Vertical base skirt
	PushQuad(local_tris_, tri_slots_, 0, Vec3d(-b0, y_b0,  b0), Vec3d( b0, y_b0,  b0), Vec3d( b0, y_b1,  b0), Vec3d(-b0, y_b1,  b0), Vec3d( 0, 0,  1));
	PushQuad(local_tris_, tri_slots_, 0, Vec3d( b0, y_b0, -b0), Vec3d(-b0, y_b0, -b0), Vec3d(-b0, y_b1, -b0), Vec3d( b0, y_b1, -b0), Vec3d( 0, 0, -1));
	PushQuad(local_tris_, tri_slots_, 0, Vec3d( b0, y_b0,  b0), Vec3d( b0, y_b0, -b0), Vec3d( b0, y_b1, -b0), Vec3d( b0, y_b1,  b0), Vec3d( 1, 0,  0));
	PushQuad(local_tris_, tri_slots_, 0, Vec3d(-b0, y_b0, -b0), Vec3d(-b0, y_b0,  b0), Vec3d(-b0, y_b1,  b0), Vec3d(-b0, y_b1, -b0), Vec3d(-1, 0,  0));
	// Beveled upper collar of base
	PushQuad(local_tris_, tri_slots_, 0, Vec3d(-b0, y_b1,  b0), Vec3d( b0, y_b1,  b0), Vec3d( b1, y_b2,  b1), Vec3d(-b1, y_b2,  b1), Vec3d( 0, 0.5,  0.86));
	PushQuad(local_tris_, tri_slots_, 0, Vec3d( b0, y_b1, -b0), Vec3d(-b0, y_b1, -b0), Vec3d(-b1, y_b2, -b1), Vec3d( b1, y_b2, -b1), Vec3d( 0, 0.5, -0.86));
	PushQuad(local_tris_, tri_slots_, 0, Vec3d( b0, y_b1,  b0), Vec3d( b0, y_b1, -b0), Vec3d( b1, y_b2, -b1), Vec3d( b1, y_b2,  b1), Vec3d( 0.86, 0.5,  0));
	PushQuad(local_tris_, tri_slots_, 0, Vec3d(-b0, y_b1, -b0), Vec3d(-b0, y_b1,  b0), Vec3d(-b1, y_b2,  b1), Vec3d(-b1, y_b2, -b1), Vec3d(-0.86, 0.5,  0));
	// Top flat deck of base
	PushQuad(local_tris_, tri_slots_, 0,
		Vec3d(-b1, y_b2,  b1), Vec3d( b1, y_b2,  b1), Vec3d( b1, y_b2, -b1), Vec3d(-b1, y_b2, -b1),
		Vec3d(0.0, 1.0, 0.0));

	// 2. Smooth-normal frustum split cleanly at reflective white collar bands (zero z-fighting)
	auto radius_at = [&](double y) {
		const double u = Clamp((y - hb) / hc, 0.0, 1.0);
		return kConeRBot + (kConeRTop - kConeRBot) * u;
	};
	// Small molded flange lip meeting the rubber base (slot 1 = orange)
	PushRingY(local_tris_, tri_slots_, 1, oy + hb, oy + 0.24, kConeRBot + 0.03, radius_at(0.24), true);
	// Lower orange body
	PushRingY(local_tris_, tri_slots_, 1, oy + 0.24, oy + 1.05, radius_at(0.24), radius_at(1.05), true);
	// Lower reflective white band (slot 2 = white)
	PushRingY(local_tris_, tri_slots_, 2, oy + 1.05, oy + 1.30, radius_at(1.05), radius_at(1.30), true);
	// Middle orange band
	PushRingY(local_tris_, tri_slots_, 1, oy + 1.30, oy + 1.46, radius_at(1.30), radius_at(1.46), true);
	// Upper reflective white band
	PushRingY(local_tris_, tri_slots_, 2, oy + 1.46, oy + 1.70, radius_at(1.46), radius_at(1.70), true);
	// Upper orange tip
	PushRingY(local_tris_, tri_slots_, 1, oy + 1.70, oy + kTotalHeight, radius_at(1.70), kConeRTop, true);
	// Top rim & dark recessed bore (slot 0 = rubber)
	constexpr double r_bore = kConeRTop * 0.62;
	PushAnnulusY(local_tris_, tri_slots_, 1, oy + kTotalHeight, r_bore, kConeRTop, true);
	PushRingY(local_tris_, tri_slots_, 0, oy + kTotalHeight - 0.14, oy + kTotalHeight, r_bore, r_bore, false);
	PushAnnulusY(local_tris_, tri_slots_, 0, oy + kTotalHeight - 0.14, 0.001, r_bore, true);
}

void TrafficConeSystem::BuildSupportPoints() {
	support_points_.clear();
	const double oy = -com_height_;
	// 4 bottom rubber base corners + 4 edge midpoints (wide, rock-solid resting footprint)
	const double b = kBaseHalf;
	for (double sx : { -b, b }) {
		for (double sz : { -b, b }) {
			support_points_.push_back({ Vec3d(sx, oy, sz), kFrictionRubber, 0.0 });
			support_points_.push_back({ Vec3d(sx, oy + kBaseHeight, sz), kFrictionRubber, 0.0 });
		}
	}
	support_points_.push_back({ Vec3d(0.0, oy,  b), kFrictionRubber, 0.0 });
	support_points_.push_back({ Vec3d(0.0, oy, -b), kFrictionRubber, 0.0 });
	support_points_.push_back({ Vec3d( b, oy, 0.0), kFrictionRubber, 0.0 });
	support_points_.push_back({ Vec3d(-b, oy, 0.0), kFrictionRubber, 0.0 });

	// 3 circular PVC rings (8 samples each) along the tapered cone frustum
	auto add_ring = [&](double y, double r) {
		for (int i = 0; i < 8; ++i) {
			const double a = constants::kTwoPi * static_cast<double>(i) / 8.0;
			support_points_.push_back({ Vec3d(r * std::cos(a), oy + y, r * std::sin(a)), kFrictionPvc, 0.0 });
		}
	};
	add_ring(0.55, 0.37);
	add_ring(1.22, 0.25);
	add_ring(kTotalHeight, kConeRTop);
}

void TrafficConeSystem::RegisterMaterials(RenderScene& scene) {
	Material rubber;
	rubber.ambient = Vec3f(0.06f, 0.06f, 0.07f);
	rubber.diffuse = Vec3f(0.14f, 0.14f, 0.16f);
	rubber.specular = Vec3f(0.12f, 0.12f, 0.13f);
	rubber.specular_exp = 10.0f;
	rubber.alpha = 1.0f;
	mtl_rubber_ = scene.RegisterMaterial("cone_rubber", rubber);

	Material orange;
	orange.ambient = Vec3f(0.42f, 0.14f, 0.02f);
	orange.diffuse = Vec3f(0.98f, 0.32f, 0.04f);
	orange.specular = Vec3f(0.32f, 0.24f, 0.20f);
	orange.specular_exp = 28.0f;
	orange.alpha = 1.0f;
	mtl_orange_ = scene.RegisterMaterial("cone_orange", orange);

	Material white;
	white.ambient = Vec3f(0.46f, 0.46f, 0.48f);
	white.diffuse = Vec3f(0.95f, 0.96f, 0.98f);
	white.specular = Vec3f(0.75f, 0.78f, 0.82f);
	white.specular_exp = 64.0f;
	white.alpha = 1.0f;
	mtl_white_ = scene.RegisterMaterial("cone_white", white);
}

void TrafficConeSystem::AddCone(const Vec3d& base_center_pos, bool start_sleeping) {
	TrafficCone c;
	c.spawn_base_pos = base_center_pos;
	c.rb.SetMassAndInertia(kBaseMass + kConeMass, inertia_local_);
	c.rb.position = Vec3d(base_center_pos.x, base_center_pos.y + com_height_, base_center_pos.z);
	c.rb.orientation = Quatd::Identity();
	c.rb.velocity = Vec3d(0.0);
	c.rb.angular_velocity = Vec3d(0.0);
	c.rb.sleeping = start_sleeping;
	c.rb.grounded = start_sleeping;
	c.rb.sleep_timer = start_sleeping ? 1.0 : 0.0;
	cones_.push_back(c);
}

void TrafficConeSystem::SpawnDefaultBoundaryCones(double ground_y) {
	ground_y_ = ground_y;
	cones_.clear();
	cones_.reserve(10);

	constexpr double kOffsetsX[5] = { 4.5, 7.5, 10.5, 13.5, 16.5 };
	constexpr double kRightZs[5]  = { 0.55, -0.45, 0.15, -0.65, 0.40 };

	const double left_sign_x  = (static_cast<double>(DiggingGame2WorldGenerator::kWorldMinX - 1) + 0.5) * constants::kBlockWidth;
	const double right_sign_x = (static_cast<double>(DiggingGame2WorldGenerator::kWorldMaxX + 1) + 0.5) * constants::kBlockWidth;

	// Right end: 5 staggered cones beyond Right Danger Sign (x = +303.0)
	for (int i = 0; i < 5; ++i) {
		AddCone(Vec3d(right_sign_x + kOffsetsX[i], ground_y, kRightZs[i]), true);
	}
	// Left end: 5 symmetrically staggered cones beyond Left Danger Sign (x = -303.0)
	for (int i = 0; i < 5; ++i) {
		AddCone(Vec3d(left_sign_x - kOffsetsX[i], ground_y, -kRightZs[i]), true);
	}
}

double TrafficConeSystem::GetMaxSafeDt(double max_dt) const {
	double best = max_dt;
	constexpr double kMaxStep = 0.08;
	for (const TrafficCone& c : cones_) {
		if (c.rb.sleeping) continue;
		const double pt_speed = Length(c.rb.velocity) + Length(c.rb.angular_velocity) * (kTotalHeight - com_height_);
		if (pt_speed > 1e-6) {
			best = std::min(best, kMaxStep / pt_speed);
		}
	}
	return std::max(std::min(best, max_dt), 1e-4);
}

void TrafficConeSystem::Step(double dt, Pod& pod, const ICollisionWorld& terrain,
	const std::vector<GuardRailSystem::Box3D>& extra_colliders) {
	if (cones_.empty() || dt <= 0.0) return;

	const PodCollider pod_col = BuildPodCollider(pod);
	const double left_sign_x  = (static_cast<double>(DiggingGame2WorldGenerator::kWorldMinX - 1) + 0.5) * constants::kBlockWidth;
	const double right_sign_x = (static_cast<double>(DiggingGame2WorldGenerator::kWorldMaxX + 1) + 0.5) * constants::kBlockWidth;
	const DangerSignCollider sign_cols[2] = {
		{ Vec3d(left_sign_x  - 2.8, ground_y_, -6.0), Vec3d(left_sign_x  + 2.8, ground_y_ + 8.7, -4.0) },
		{ Vec3d(right_sign_x - 2.8, ground_y_, -6.0), Vec3d(right_sign_x + 2.8, ground_y_ + 8.7, -4.0) },
	};

	const size_t n = cones_.size();
	// 1. Broadphase wake checks (Pod proximity, moving neighbor cone, or dug-out ground)
	for (size_t i = 0; i < n; ++i) {
		TrafficCone& c = cones_[i];
		if (!c.rb.sleeping) continue;

		if (LengthSq(c.rb.position - pod_col.pos) < 6.0 * 6.0) {
			c.rb.Wake();
			continue;
		}
		bool wake_by_neighbor = false;
		for (size_t j = 0; j < n; ++j) {
			if (i == j || cones_[j].rb.sleeping) continue;
			if (LengthSq(c.rb.position - cones_[j].rb.position) < 2.6 * 2.6) {
				wake_by_neighbor = true;
				break;
			}
		}
		if (wake_by_neighbor) {
			c.rb.Wake();
			continue;
		}
		// Check if support block beneath cone base was dug out
		const Vec3d base_pt = c.rb.position + c.rb.orientation.RotateVec(Vec3d(0.0, -com_height_ - 0.08, 0.0));
		if (base_pt.z >= -kSlabHalfZ && base_pt.z <= kSlabHalfZ) {
			const Vec2i cell = terrain.WorldToCell(Vec3d(base_pt.x, base_pt.y, 0.0));
			if (!terrain.HasBlock(cell)) {
				c.rb.Wake();
			}
		}
	}

	// Quick early-out when every cone is asleep
	bool any_awake = false;
	for (const TrafficCone& c : cones_) {
		if (!c.rb.sleeping) { any_awake = true; break; }
	}
	if (!any_awake) return;

	// 2. Integrate velocities (gravity + gyroscopic coupling + light damping)
	const Vec3d gravity(0.0, -constants::kGravity, 0.0);
	for (TrafficCone& c : cones_) {
		c.rb.grounded = false;
		c.rb.IntegrateVelocity(dt, gravity, 0.15, 0.25);
	}

	// 3. Collect exact 3D contacts for awake cones
	std::vector<Contact> contacts;
	contacts.reserve(n * 12);

	const double oy = -com_height_;
	const double top_local = kTotalHeight - com_height_;

	for (size_t i = 0; i < n; ++i) {
		TrafficCone& c = cones_[i];
		if (c.rb.sleeping) continue;
		const Vec3d pos = c.rb.position;
		const Quatd q = c.rb.orientation;

		// 3a. Terrain & rear meadow shelf contacts
		const int32_t cx_min = terrain.WorldToCell(Vec3d(pos.x - 2.2, pos.y, 0.0)).x;
		const int32_t cx_max = terrain.WorldToCell(Vec3d(pos.x + 2.2, pos.y, 0.0)).x;
		const int32_t cy_min = terrain.WorldToCell(Vec3d(pos.x, pos.y - 2.2, 0.0)).y;
		const int32_t cy_max = terrain.WorldToCell(Vec3d(pos.x, pos.y + 2.2, 0.0)).y;

		for (const SupportPoint& sp : support_points_) {
			const Vec3d wp = pos + q.RotateVec(sp.local_pos);

			// Rear meadow shelf (z in [-36, -2.5], y <= ground_y)
			if (wp.z <= -kSlabHalfZ && wp.z >= kRearShelfMinZ && wp.y < ground_y_) {
				Contact ct;
				ct.idx_a = static_cast<int>(i);
				ct.idx_b = -1;
				ct.point = Vec3d(wp.x, ground_y_, wp.z);
				ct.normal = Vec3d(0.0, 1.0, 0.0);
				ct.penetration = ground_y_ - wp.y;
				ct.restitution = kConeRestitutionWorld;
				ct.friction = sp.friction;
				BuildTangentBasis(ct.normal, ct.t1, ct.t2);
				contacts.push_back(ct);
				c.rb.grounded = true;
			}

			// Danger Sign static 3D AABB colliders
			for (const DangerSignCollider& sc : sign_cols) {
				Vec3d hit_n, hit_cp;
				double hit_pen = 0.0;
				if (PointVsAabbPenetration(wp, 0.02, sc.bmin, sc.bmax, hit_n, hit_pen, hit_cp)) {
					Contact ct;
					ct.idx_a = static_cast<int>(i);
					ct.idx_b = -1;
					ct.point = hit_cp;
					ct.normal = hit_n;
					ct.penetration = hit_pen;
					ct.restitution = kConeRestitutionWorld;
					ct.friction = sp.friction;
					BuildTangentBasis(ct.normal, ct.t1, ct.t2);
					contacts.push_back(ct);
				}
			}

			// L-shaped boundary guardrail 3D AABB colliders
			for (const GuardRailSystem::Box3D& ec : extra_colliders) {
				Vec3d hit_n, hit_cp;
				double hit_pen = 0.0;
				if (PointVsAabbPenetration(wp, 0.02, ec.min, ec.max, hit_n, hit_pen, hit_cp)) {
					Contact ct;
					ct.idx_a = static_cast<int>(i);
					ct.idx_b = -1;
					ct.point = hit_cp;
					ct.normal = hit_n;
					ct.penetration = hit_pen;
					ct.restitution = kConeRestitutionWorld;
					ct.friction = sp.friction;
					BuildTangentBasis(ct.normal, ct.t1, ct.t2);
					contacts.push_back(ct);
				}
			}

			// Playable block slab (z in [-2.5, +2.5])
			if (wp.z >= -kSlabHalfZ && wp.z <= kSlabHalfZ) {
				Vec3d best_n(0.0, 1.0, 0.0);
				Vec3d best_cp = wp;
				double best_pen = 0.0;
				bool hit_block = false;
				for (int32_t gy = cy_min; gy <= cy_max; ++gy) {
					for (int32_t gx = cx_min; gx <= cx_max; ++gx) {
						Vec2d bmin2, bmax2;
						if (!terrain.GetBlockSolidBounds(Vec2i(gx, gy), bmin2, bmax2)) continue;
						const Vec3d bmin(bmin2.x, bmin2.y, -kSlabHalfZ);
						const Vec3d bmax(bmax2.x, bmax2.y,  kSlabHalfZ);
						if (wp.x < bmin.x || wp.x > bmax.x || wp.y < bmin.y || wp.y > bmax.y) continue;
						// Pick nearest EXPOSED face (suppress internal seams shared with adjacent solid blocks)
						const double cands[6] = {
							wp.x - bmin.x, bmax.x - wp.x,
							wp.y - bmin.y, bmax.y - wp.y,
							wp.z - bmin.z, bmax.z - wp.z
						};
						const Vec3d norms[6] = {
							Vec3d(-1, 0, 0), Vec3d( 1, 0, 0),
							Vec3d( 0, -1, 0), Vec3d( 0, 1, 0),
							Vec3d( 0, 0, -1), Vec3d( 0, 0, 1)
						};
						const Vec3d cps[6] = {
							Vec3d(bmin.x, wp.y, wp.z), Vec3d(bmax.x, wp.y, wp.z),
							Vec3d(wp.x, bmin.y, wp.z), Vec3d(wp.x, bmax.y, wp.z),
							Vec3d(wp.x, wp.y, bmin.z), Vec3d(wp.x, wp.y, bmax.z)
						};
						const bool blocked[6] = {
							terrain.HasBlock(Vec2i(gx - 1, gy)),
							terrain.HasBlock(Vec2i(gx + 1, gy)),
							terrain.HasBlock(Vec2i(gx, gy - 1)),
							terrain.HasBlock(Vec2i(gx, gy + 1)),
							false, false
						};
						bool found_face = false;
						double hpen = 0.0;
						Vec3d hn(0.0, 1.0, 0.0);
						Vec3d hcp = wp;
						for (int f = 0; f < 6; ++f) {
							if (blocked[f]) continue;
							if (!found_face || cands[f] < hpen) {
								found_face = true;
								hpen = cands[f];
								hn = norms[f];
								hcp = cps[f];
							}
						}
						if (found_face && (!hit_block || hpen < best_pen)) {
							hit_block = true;
							best_pen = hpen;
							best_n = hn;
							best_cp = hcp;
						}
					}
				}
				if (hit_block && best_pen > 0.0) {
					Contact ct;
					ct.idx_a = static_cast<int>(i);
					ct.idx_b = -1;
					ct.point = best_cp;
					ct.normal = best_n;
					ct.penetration = best_pen;
					ct.restitution = kConeRestitutionWorld;
					ct.friction = sp.friction;
					BuildTangentBasis(ct.normal, ct.t1, ct.t2);
					contacts.push_back(ct);
					if (best_n.y > 0.5) c.rb.grounded = true;
				}
			}
		}

		// 3b. Pod 3D hull capsule, tapered drill & track OBB collisions
		if (LengthSq(pos - pod_col.pos) < 5.2 * 5.2) {
			const Vec3d cone_a = pos + q.RotateVec(Vec3d(0.0, oy + 0.10, 0.0));
			const Vec3d cone_b = pos + q.RotateVec(Vec3d(0.0, top_local, 0.0));
			bool hit_pod = false;

			auto add_pod_contact = [&](const Vec3d& cp, const Vec3d& n, double pen) {
				if (pen <= 0.0) return;
				Contact ct;
				ct.idx_a = static_cast<int>(i);
				ct.idx_b = -2;
				ct.point = cp;
				ct.normal = n;
				ct.ref_vel = pod_col.VelocityAt(cp);
				ct.penetration = pen;
				ct.restitution = kConeRestitutionPod;
				ct.friction = kConeFrictionPod;
				BuildTangentBasis(ct.normal, ct.t1, ct.t2);
				contacts.push_back(ct);
				hit_pod = true;
			};

			// Test cone support points against Pod body Z-capsule, drill cone, and tracks OBB
			const Quatd pod_rot_inv = pod_col.rot.Conjugate();
			for (const SupportPoint& sp : support_points_) {
				const Vec3d wp = pos + q.RotateVec(sp.local_pos);
				// Body Z-capsule
				{
					const Vec3d cap_pt = ClosestPointOnSegment(wp, pod_col.cap_a, pod_col.cap_b);
					const Vec3d diff = wp - cap_pt;
					const double d2 = Dot(diff, diff);
					if (d2 < pod_col.cap_r * pod_col.cap_r) {
						const double d = std::sqrt(d2);
						const Vec3d n = (d > 1e-8) ? (diff / d) : SafeNormalize(pos - pod_col.pos, Vec3d(1.0, 0.0, 0.0));
						add_pod_contact(cap_pt + n * pod_col.cap_r, n, pod_col.cap_r - d);
					}
				}
				// Tapered drill cone
				if (pod_col.has_drill) {
					double t = 0.0;
					const Vec3d d_pt = ClosestPointOnSegment(wp, pod_col.drill_a, pod_col.drill_b, &t);
					const double dr = pod_col.drill_ra + (pod_col.drill_rb - pod_col.drill_ra) * t;
					const Vec3d diff = wp - d_pt;
					const double d2 = Dot(diff, diff);
					if (d2 < dr * dr) {
						const double d = std::sqrt(d2);
						const Vec3d n = (d > 1e-8) ? (diff / d) : SafeNormalize(pos - pod_col.pos, Vec3d(1.0, 0.0, 0.0));
						add_pod_contact(d_pt + n * dr, n, dr - d);
					}
				}
				// Tracks OBB in Pod local frame
				{
					const Vec3d lp = pod_rot_inv.RotateVec(wp - pod_col.pos);
					Vec3d ln, lcp;
					double lpen = 0.0;
					if (PointVsAabbPenetration(lp, 0.0,
						pod_col.track_center_local - pod_col.track_half_local,
						pod_col.track_center_local + pod_col.track_half_local,
						ln, lpen, lcp)) {
						add_pod_contact(pod_col.pos + pod_col.rot.RotateVec(lcp), pod_col.rot.RotateVec(ln), lpen);
					}
				}
			}

			// Also test cone central axis segment vs Pod body Z-capsule & drill cone
			{
				const ClosestSegResult cr = ClosestPointsSegments(cone_a, cone_b, pod_col.cap_a, pod_col.cap_b);
				const double cone_r = kConeRBot + (kConeRTop - kConeRBot) * cr.s;
				const double sum_r = cone_r + pod_col.cap_r;
				const Vec3d diff = cr.p1 - cr.p2;
				const double d2 = Dot(diff, diff);
				if (d2 < sum_r * sum_r) {
					const double d = std::sqrt(d2);
					const Vec3d n = (d > 1e-8) ? (diff / d) : SafeNormalize(pos - pod_col.pos, Vec3d(1.0, 0.0, 0.0));
					add_pod_contact(cr.p2 + n * pod_col.cap_r, n, sum_r - d);
				}
			}
			if (pod_col.has_drill) {
				const ClosestSegResult cr = ClosestPointsSegments(cone_a, cone_b, pod_col.drill_a, pod_col.drill_b);
				const double cone_r = kConeRBot + (kConeRTop - kConeRBot) * cr.s;
				const double dr = pod_col.drill_ra + (pod_col.drill_rb - pod_col.drill_ra) * cr.t;
				const double sum_r = cone_r + dr;
				const Vec3d diff = cr.p1 - cr.p2;
				const double d2 = Dot(diff, diff);
				if (d2 < sum_r * sum_r) {
					const double d = std::sqrt(d2);
					const Vec3d n = (d > 1e-8) ? (diff / d) : SafeNormalize(pos - pod_col.pos, Vec3d(1.0, 0.0, 0.0));
					add_pod_contact(cr.p2 + n * dr, n, sum_r - d);
				}
			}

			if (hit_pod) c.pod_hits++;
		}
	}

	// 3c. Cone-vs-Cone 3D capsule + base-sphere chain-reaction contacts
	for (size_t i = 0; i < n; ++i) {
		for (size_t j = i + 1; j < n; ++j) {
			if (cones_[i].rb.sleeping && cones_[j].rb.sleeping) continue;
			const Vec3d diff_c = cones_[i].rb.position - cones_[j].rb.position;
			if (LengthSq(diff_c) > 2.35 * 2.35) continue;

			const Quatd qa = cones_[i].rb.orientation;
			const Quatd qb = cones_[j].rb.orientation;
			const Vec3d a0 = cones_[i].rb.position + qa.RotateVec(Vec3d(0.0, oy + 0.08, 0.0));
			const Vec3d a1 = cones_[i].rb.position + qa.RotateVec(Vec3d(0.0, top_local, 0.0));
			const Vec3d b0 = cones_[j].rb.position + qb.RotateVec(Vec3d(0.0, oy + 0.08, 0.0));
			const Vec3d b1 = cones_[j].rb.position + qb.RotateVec(Vec3d(0.0, top_local, 0.0));

			const ClosestSegResult cr = ClosestPointsSegments(a0, a1, b0, b1);
			const double ra = (kConeRBot + 0.14) + (kConeRTop - (kConeRBot + 0.14)) * cr.s;
			const double rb = (kConeRBot + 0.14) + (kConeRTop - (kConeRBot + 0.14)) * cr.t;
			const double sum_r = ra + rb;
			const Vec3d diff = cr.p1 - cr.p2;
			const double d2 = Dot(diff, diff);
			if (d2 < sum_r * sum_r) {
				const double d = std::sqrt(d2);
				const Vec3d n = (d > 1e-8) ? (diff / d) : SafeNormalize(diff_c, Vec3d(1.0, 0.0, 0.0));
				Contact ct;
				ct.idx_a = static_cast<int>(i);
				ct.idx_b = static_cast<int>(j);
				ct.point = cr.p2 + n * (rb - 0.5 * (sum_r - d));
				ct.normal = n;
				ct.penetration = sum_r - d;
				ct.restitution = kConeRestitutionCone;
				ct.friction = kConeFrictionCone;
				BuildTangentBasis(ct.normal, ct.t1, ct.t2);
				contacts.push_back(ct);
				cones_[i].rb.Wake();
				cones_[j].rb.Wake();
				cones_[i].cone_hits++;
				cones_[j].cone_hits++;
			}
		}
	}

	// 4. Sequential Impulse (PGS) solver — 6 iterations with Baumgarte stabilization + Coulomb friction
	Vec3d pod_recoil_impulse(0.0);
	constexpr int kIters = 6;
	constexpr double kBeta = 0.25;
	constexpr double kSlop = 0.002;
	const double inv_dt = 1.0 / dt;

	for (int iter = 0; iter < kIters; ++iter) {
		for (Contact& ct : contacts) {
			RigidBody3D& a = cones_[static_cast<size_t>(ct.idx_a)].rb;
			const Vec3d ra = ct.point - a.position;
			const Vec3d va = a.GetVelocityAtWorldPoint(ct.point);

			Vec3d vb = ct.ref_vel;
			Vec3d rb(0.0);
			double inv_mass_sum = a.inv_mass;
			if (ct.idx_b >= 0) {
				RigidBody3D& b = cones_[static_cast<size_t>(ct.idx_b)].rb;
				rb = ct.point - b.position;
				vb = b.GetVelocityAtWorldPoint(ct.point);
				inv_mass_sum += b.inv_mass;
			}
			const Vec3d rel_v = va - vb;

			// Normal effective mass
			const Vec3d rna = Cross(ra, ct.normal);
			double kn = inv_mass_sum + Dot(Cross(a.ApplyInvInertiaWorld(rna), ra), ct.normal);
			if (ct.idx_b >= 0) {
				RigidBody3D& b = cones_[static_cast<size_t>(ct.idx_b)].rb;
				const Vec3d rnb = Cross(rb, ct.normal);
				kn += Dot(Cross(b.ApplyInvInertiaWorld(rnb), rb), ct.normal);
			}
			if (kn <= 1e-12) continue;

			const double vn = Dot(rel_v, ct.normal);
			const double bias = std::min(4.0, (kBeta * inv_dt) * std::max(0.0, ct.penetration - kSlop));
			const double e = (vn < -1.0) ? ct.restitution : 0.0;
			double jn = (-(1.0 + e) * vn + bias) / kn;

			const double old_n = ct.accum_n;
			ct.accum_n = std::max(0.0, old_n + jn);
			jn = ct.accum_n - old_n;

			const Vec3d imp_n = ct.normal * jn;
			a.ApplyImpulseAtPoint(imp_n, ct.point);
			if (ct.idx_b >= 0) {
				cones_[static_cast<size_t>(ct.idx_b)].rb.ApplyImpulseAtPoint(-imp_n, ct.point);
			} else if (ct.idx_b == -2) {
				pod_recoil_impulse -= imp_n;
			}

			// Coulomb friction (2 tangent directions)
			const double max_f = ct.friction * ct.accum_n;
			auto solve_tangent = [&](const Vec3d& tdir, double& accum_t) {
				const Vec3d rta = Cross(ra, tdir);
				double kt = inv_mass_sum + Dot(Cross(a.ApplyInvInertiaWorld(rta), ra), tdir);
				if (ct.idx_b >= 0) {
					RigidBody3D& b = cones_[static_cast<size_t>(ct.idx_b)].rb;
					const Vec3d rtb = Cross(rb, tdir);
					kt += Dot(Cross(b.ApplyInvInertiaWorld(rtb), rb), tdir);
				}
				if (kt <= 1e-12) return;
				const Vec3d va2 = a.GetVelocityAtWorldPoint(ct.point);
				const Vec3d vb2 = (ct.idx_b >= 0) ? cones_[static_cast<size_t>(ct.idx_b)].rb.GetVelocityAtWorldPoint(ct.point) : ct.ref_vel;
				const double vt = Dot(va2 - vb2, tdir);
				double jt = -vt / kt;
				const double old_t = accum_t;
				accum_t = Clamp(old_t + jt, -max_f, max_f);
				jt = accum_t - old_t;
				const Vec3d imp_t = tdir * jt;
				a.ApplyImpulseAtPoint(imp_t, ct.point);
				if (ct.idx_b >= 0) {
					cones_[static_cast<size_t>(ct.idx_b)].rb.ApplyImpulseAtPoint(-imp_t, ct.point);
				} else if (ct.idx_b == -2) {
					pod_recoil_impulse -= imp_t;
				}
			};
			solve_tangent(ct.t1, ct.accum_t1);
			solve_tangent(ct.t2, ct.accum_t2);
		}
	}

	// Apply subtle horizontal recoil to the heavy steel Pod (plastic cones crush/deflect instead of lifting the rig)
	if (LengthSq(pod_recoil_impulse) > 1e-12) {
		const double inv_m = (pod.Stats().body_mass > 1e-6) ? (1.0 / pod.Stats().body_mass) : 0.0;
		const double dv_x = Clamp(pod_recoil_impulse.x * inv_m * 0.15, -0.35, 0.35);
		pod.Body().velocity.x += dv_x;
	}

	// 5. Integrate positions & orientations, plus light static-contact positional correction
	for (TrafficCone& c : cones_) {
		if (c.rb.sleeping) continue;
		c.rb.IntegratePosition(dt);
	}

	for (const Contact& ct : contacts) {
		if (ct.idx_b != -1) continue;
		const double corr = std::max(0.0, ct.penetration - 0.003) * 0.45;
		if (corr > 0.0) {
			cones_[static_cast<size_t>(ct.idx_a)].rb.position += ct.normal * corr;
		}
	}

	// 6. Telemetry & sleep hysteresis
	for (TrafficCone& c : cones_) {
		const Vec3d base_now = c.rb.position + c.rb.orientation.RotateVec(Vec3d(0.0, -com_height_, 0.0));
		c.max_displacement = std::max(c.max_displacement, Length(base_now - c.spawn_base_pos));
		const Vec3d up_now = c.rb.orientation.RotateVec(Vec3d(0.0, 1.0, 0.0));
		const double tilt = std::acos(Clamp(up_now.y, -1.0, 1.0));
		c.max_tilt_rad = std::max(c.max_tilt_rad, tilt);

		if (c.rb.position.y < ground_y_ - 200.0) {
			c.rb.velocity = Vec3d(0.0);
			c.rb.angular_velocity = Vec3d(0.0);
			c.rb.sleeping = true;
			continue;
		}

		if (c.rb.grounded && Length(c.rb.velocity) < 0.06 && Length(c.rb.angular_velocity) < 0.08) {
			c.rb.sleep_timer += dt;
			if (c.rb.sleep_timer >= 0.35) {
				c.rb.velocity = Vec3d(0.0);
				c.rb.angular_velocity = Vec3d(0.0);
				c.rb.sleeping = true;
			}
		} else {
			c.rb.sleep_timer = 0.0;
		}
	}
}

void TrafficConeSystem::EmitTriangles(std::vector<Triangle>& dst, const XYBounds& visible) const {
	constexpr double kCullMargin = 12.0;
	const int32_t slot_mtls[3] = { mtl_rubber_, mtl_orange_, mtl_white_ };
	for (const TrafficCone& c : cones_) {
		const Vec3d& p = c.rb.position;
		if (p.x < visible.x_min - kCullMargin || p.x > visible.x_max + kCullMargin ||
		    p.y < visible.y_min - kCullMargin || p.y > visible.y_max + kCullMargin) {
			continue;
		}
		const Mat4d xform = Translate(p) * c.rb.orientation.ToMat4d();
		for (size_t i = 0; i < local_tris_.size(); ++i) {
			Triangle t = local_tris_[i].Transformed(xform);
			t.material_id = slot_mtls[tri_slots_[i]];
			dst.push_back(t);
		}
	}
}

} // namespace dg4
