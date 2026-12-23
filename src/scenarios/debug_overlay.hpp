#pragma once

#include "assets/mesh_primitives.hpp"
#include "core/math.hpp"
#include "render/render_scene.hpp"
#include "world/world.hpp"

#include <cstdint>
#include <vector>

namespace dg4 {

// Genuine 3D ray-traced physics debug overlay (velocity/force arrows, gear suspension struts,
// ground contacts, and active digging cell bounds — rendered as real 3D meshes, zero 2D hacks).
class PhysicsDebugOverlay {
public:
	PhysicsDebugOverlay();

	void RegisterMaterials(RenderScene& scene);
	void EmitTriangles(std::vector<Triangle>& dst, const World& world) const;

private:
	void EmitSegment3D(std::vector<Triangle>& dst, const Vec3d& a, const Vec3d& b,
		double half_thickness, int32_t mtl_id) const;
	void EmitArrow3D(std::vector<Triangle>& dst, const Vec3d& origin, const Vec3d& vec,
		double scale, double thickness, int32_t mtl_id) const;

	std::vector<Triangle> unit_cube_;
	int32_t mtl_vel_ = 0;
	int32_t mtl_force_ = 0;
	int32_t mtl_spring_ = 0;
	int32_t mtl_contact_ = 0;
	int32_t mtl_dig_ = 0;
};

} // namespace dg4
