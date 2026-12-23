#pragma once

#include "core/math.hpp"

#include <cstdint>
#include <vector>

namespace dg4 {

struct Triangle {
	Vec3d v[3]{};
	Vec2f uv[3]{};
	Vec3d n[3]{};
	int32_t material_id = 0;
	float alpha_scale = 1.0f;
	bool has_normals = false;

	Triangle() = default;
	Triangle(const Vec3d& v0, const Vec3d& v1, const Vec3d& v2,
		int32_t mtl_id = 0,
		const Vec2f& uv0 = Vec2f(0.0f),
		const Vec2f& uv1 = Vec2f(0.0f),
		const Vec2f& uv2 = Vec2f(0.0f),
		float alpha_scale_ = 1.0f)
		: v{ v0, v1, v2 }, uv{ uv0, uv1, uv2 }, material_id(mtl_id), alpha_scale(alpha_scale_) {}

	Triangle& SetNormals(const Vec3d& n0, const Vec3d& n1, const Vec3d& n2) {
		n[0] = SafeNormalize(n0, Vec3d(0.0, 1.0, 0.0));
		n[1] = SafeNormalize(n1, Vec3d(0.0, 1.0, 0.0));
		n[2] = SafeNormalize(n2, Vec3d(0.0, 1.0, 0.0));
		has_normals = true;
		return *this;
	}

	Triangle Transformed(const Mat4d& m) const {
		Triangle out = *this;
		for (int i = 0; i < 3; ++i) {
			out.v[i] = TransformPoint(m, v[i]);
			assert(IsFinite(out.v[i]));
			if (has_normals) {
				out.n[i] = TransformNormal(m, n[i]);
				assert(IsFinite(out.n[i]));
			}
		}
		return out;
	}
};

// Produces a 12-triangle box centered at origin with half-extents `half_extents`.
// Face order matches CSRT's Triangle::Cube:
//   0..1: down (-Y), 2..3: front (+Z), 4..5: left (-X),
//   6..7: up (+Y),   8..9: right (+X), 10..11: back (-Z)
std::vector<Triangle> MakeCubeTriangles(const Vec3d& half_extents, int32_t material_id = 0);

// Appends a transformed copy of `local_tris` into `dst`, optionally overriding material_id / alpha_scale.
void EmitTransformedTriangles(
	std::vector<Triangle>& dst,
	const std::vector<Triangle>& local_tris,
	const Mat4d& transform,
	int32_t material_override = -1,
	float alpha_scale_override = -1.0f);

} // namespace dg4
