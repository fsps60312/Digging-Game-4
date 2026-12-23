#include "assets/mesh_primitives.hpp"

namespace dg4 {

std::vector<Triangle> MakeCubeTriangles(const Vec3d& half_extents, int32_t material_id) {
	const Vec3d ps[8] = {
		Vec3d(-half_extents.x, -half_extents.y,  half_extents.z),
		Vec3d( half_extents.x, -half_extents.y,  half_extents.z),
		Vec3d(-half_extents.x, -half_extents.y, -half_extents.z),
		Vec3d( half_extents.x, -half_extents.y, -half_extents.z),
		Vec3d(-half_extents.x,  half_extents.y,  half_extents.z),
		Vec3d( half_extents.x,  half_extents.y,  half_extents.z),
		Vec3d(-half_extents.x,  half_extents.y, -half_extents.z),
		Vec3d( half_extents.x,  half_extents.y, -half_extents.z),
	};

	return {
		// Down (-Y)
		Triangle(ps[0], ps[2], ps[3], material_id, Vec2f(0, 0), Vec2f(0, 1), Vec2f(1, 1)),
		Triangle(ps[0], ps[3], ps[1], material_id, Vec2f(0, 0), Vec2f(1, 1), Vec2f(1, 0)),
		// Front (+Z)
		Triangle(ps[0], ps[1], ps[5], material_id, Vec2f(0, 1), Vec2f(1, 1), Vec2f(1, 0)),
		Triangle(ps[0], ps[5], ps[4], material_id, Vec2f(0, 1), Vec2f(1, 0), Vec2f(0, 0)),
		// Left (-X)
		Triangle(ps[0], ps[4], ps[6], material_id, Vec2f(1, 1), Vec2f(1, 0), Vec2f(0, 0)),
		Triangle(ps[0], ps[6], ps[2], material_id, Vec2f(1, 1), Vec2f(0, 0), Vec2f(0, 1)),
		// Up (+Y)
		Triangle(ps[7], ps[6], ps[4], material_id, Vec2f(1, 0), Vec2f(0, 0), Vec2f(0, 1)),
		Triangle(ps[7], ps[4], ps[5], material_id, Vec2f(1, 0), Vec2f(0, 1), Vec2f(1, 1)),
		// Right (+X)
		Triangle(ps[7], ps[5], ps[1], material_id, Vec2f(1, 0), Vec2f(0, 0), Vec2f(0, 1)),
		Triangle(ps[7], ps[1], ps[3], material_id, Vec2f(1, 0), Vec2f(0, 1), Vec2f(1, 1)),
		// Back (-Z)
		Triangle(ps[7], ps[3], ps[2], material_id, Vec2f(0, 0), Vec2f(0, 1), Vec2f(1, 1)),
		Triangle(ps[7], ps[2], ps[6], material_id, Vec2f(0, 0), Vec2f(1, 1), Vec2f(1, 0)),
	};
}

void EmitTransformedTriangles(
	std::vector<Triangle>& dst,
	const std::vector<Triangle>& local_tris,
	const Mat4d& transform,
	int32_t material_override,
	float alpha_scale_override) {

	dst.reserve(dst.size() + local_tris.size());
	for (const Triangle& src : local_tris) {
		Triangle t = src.Transformed(transform);
		if (material_override >= 0) t.material_id = material_override;
		if (alpha_scale_override >= 0.0f) t.alpha_scale = alpha_scale_override;
		dst.push_back(t);
	}
}

} // namespace dg4
