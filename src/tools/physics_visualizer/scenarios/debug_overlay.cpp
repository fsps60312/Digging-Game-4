#include "tools/physics_visualizer/scenarios/debug_overlay.hpp"

#include "core/constants.hpp"

#include <algorithm>
#include <cmath>

namespace dg4 {

PhysicsDebugOverlay::PhysicsDebugOverlay() {
	unit_cube_ = MakeCubeTriangles(Vec3d(1.0, 1.0, 1.0), 0);
}

void PhysicsDebugOverlay::RegisterMaterials(RenderScene& scene) {
	auto reg = [&](const char* name, const Vec3f& col) {
		Material m;
		m.ambient = col * 0.85f;
		m.diffuse = col;
		m.specular = Vec3f(0.1f);
		m.alpha = 1.0f;
		return scene.RegisterMaterial(name, m);
	};
	mtl_vel_     = reg("dbg_vel_green",      Vec3f(0.15f, 0.95f, 0.25f));
	mtl_force_   = reg("dbg_force_red",      Vec3f(0.98f, 0.20f, 0.20f));
	mtl_spring_  = reg("dbg_spring_cyan",    Vec3f(0.15f, 0.85f, 0.98f));
	mtl_contact_ = reg("dbg_contact_yellow", Vec3f(1.00f, 0.90f, 0.10f));
	mtl_dig_     = reg("dbg_dig_magenta",    Vec3f(0.95f, 0.20f, 0.95f));
}

void PhysicsDebugOverlay::EmitSegment3D(std::vector<Triangle>& dst, const Vec3d& a, const Vec3d& b,
	double half_thickness, int32_t mtl_id) const {
	const Vec3d d = b - a;
	const double len = Length(d);
	if (len < 1e-4) return;
	const Vec3d dir = d / len;
	const Vec3d ref = (std::abs(dir.z) < 0.9) ? Vec3d(0.0, 0.0, 1.0) : Vec3d(0.0, 1.0, 0.0);
	const Vec3d right = Normalize(Cross(ref, dir));
	const Vec3d up = Cross(dir, right);
	const Vec3d mid = (a + b) * 0.5;

	const Mat4d basis(
		Vec4d(dir * (len * 0.5), 0.0),
		Vec4d(right * half_thickness, 0.0),
		Vec4d(up * half_thickness, 0.0),
		Vec4d(mid, 1.0)
	);
	EmitTransformedTriangles(dst, unit_cube_, basis, mtl_id, 1.0f);
}

void PhysicsDebugOverlay::EmitArrow3D(std::vector<Triangle>& dst, const Vec3d& origin, const Vec3d& vec,
	double scale, double thickness, int32_t mtl_id) const {
	const double mag = Length(vec);
	if (mag < 0.05) return;
	const double clamped_len = std::min(mag * scale, 10.0);
	const Vec3d dir = vec / mag;
	const Vec3d tip = origin + dir * clamped_len;
	const double head_len = std::min(0.55, clamped_len * 0.35);
	const Vec3d neck = tip - dir * head_len;

	EmitSegment3D(dst, origin, neck, thickness, mtl_id);
	EmitSegment3D(dst, neck, tip, thickness * 2.2, mtl_id);
}

void PhysicsDebugOverlay::EmitTriangles(std::vector<Triangle>& dst, const World& world) const {
	const Pod& pod = world.PlayerPod();
	const Vec3d overlay_z(0.0, 0.0, 2.2); // slightly in front of pod so vectors are clearly readable
	const Vec3d pod_pos = pod.Body().position + overlay_z;

	// 1. Velocity vector (green) and net force vector (red)
	EmitArrow3D(dst, pod_pos, pod.Body().velocity, 0.45, 0.08, mtl_vel_);
	EmitArrow3D(dst, pod_pos, pod.TotalForce(),    0.25, 0.07, mtl_force_);

	// 2. Track gears: suspension spring struts (cyan) & contact indicators (yellow/magenta)
	std::vector<GearDebugSample> gears;
	gears.reserve(14);
	pod.CollectGearDebugSamples(gears);
	for (const auto& g : gears) {
		EmitSegment3D(dst, g.anchor_position, g.position, 0.05, mtl_spring_);
		if (g.on_ground || g.colliding) {
			const int32_t c_mtl = g.on_ground ? mtl_contact_ : mtl_dig_;
			const bool has_norm = LengthSq(g.contact_normal) > 1e-6;
			const Vec3d marker_pos = has_norm ? g.contact_point : (g.position + Vec3d(0.0, -g.radius, 0.0));
			EmitTransformedTriangles(dst, unit_cube_,
				Translate(marker_pos) * Scale(Vec3d(0.14)), c_mtl, 1.0f);
			if (has_norm) {
				EmitArrow3D(dst, marker_pos, g.contact_normal, 1.1, 0.04, c_mtl);
			}
		}
	}

	// 2b. Full-perimeter Pod Rounded-Roof collider outline + contact point/normal (magenta)
	{
		const RigidBody& body = pod.Body();
		const double r = pod.Stats().body_radius;
		const double th = body.theta;
		const Vec3d u(std::cos(th), std::sin(th), 0.0);
		const Vec3d v(-std::sin(th), std::cos(th), 0.0);
		const Vec3d z_off(0.0, 0.0, r + 0.25);
		constexpr int kArchSegs = 12;
		Vec3d prev = body.position - u * r - v * r + z_off;
		const Vec3d br = body.position + u * r - v * r + z_off;
		EmitSegment3D(dst, prev, br, 0.035, mtl_spring_);
		prev = br;
		for (int i = 0; i <= kArchSegs; ++i) {
			const double a = (constants::kPi * i) / static_cast<double>(kArchSegs);
			const Vec3d cur = body.position + u * (r * std::cos(a)) + v * (r * std::sin(a)) + z_off;
			EmitSegment3D(dst, prev, cur, 0.035, mtl_spring_);
			prev = cur;
		}
		EmitSegment3D(dst, prev, body.position - u * r - v * r + z_off, 0.035, mtl_spring_);
	}
	if (pod.HasLastBodyContact()) {
		const Vec3d cp = pod.LastBodyContactPoint() + Vec3d(0.0, 0.0, 2.0);
		EmitTransformedTriangles(dst, unit_cube_,
			Translate(cp) * Scale(Vec3d(0.18)), mtl_dig_, 1.0f);
		EmitArrow3D(dst, cp, pod.LastBodyContactNormal(), 2.0, 0.06, mtl_dig_);
	}

	// 3. Active digging target cell frame (magenta)
	if (const auto dig_cell = pod.DiggingCell(); dig_cell.has_value()) {
		const Vec3d c = world.Terrain().CellCenter(*dig_cell);
		const double hw = constants::kBlockWidth * 0.5;
		const double hh = constants::kBlockHeight * 0.5;
		const double zf = constants::kBlockDepth * 0.5 + 0.15;
		const Vec3d p0(c.x - hw, c.y - hh, zf);
		const Vec3d p1(c.x + hw, c.y - hh, zf);
		const Vec3d p2(c.x + hw, c.y + hh, zf);
		const Vec3d p3(c.x - hw, c.y + hh, zf);
		EmitSegment3D(dst, p0, p1, 0.08, mtl_dig_);
		EmitSegment3D(dst, p1, p2, 0.08, mtl_dig_);
		EmitSegment3D(dst, p2, p3, 0.08, mtl_dig_);
		EmitSegment3D(dst, p3, p0, 0.08, mtl_dig_);
	}
}

} // namespace dg4
