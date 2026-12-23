#pragma once

#include "core/math.hpp"

#include <cfloat>

namespace dg4 {

struct AABB {
	Vec3f mn{ FLT_MAX, FLT_MAX, FLT_MAX };
	Vec3f mx{ -FLT_MAX, -FLT_MAX, -FLT_MAX };

	constexpr AABB() = default;
	constexpr AABB(const Vec3f& mn_, const Vec3f& mx_) : mn(mn_), mx(mx_) {}

	constexpr void Expand(const Vec3f& p) {
		mn = Min(mn, p);
		mx = Max(mx, p);
	}

	constexpr void Expand(const AABB& other) {
		mn = Min(mn, other.mn);
		mx = Max(mx, other.mx);
	}

	constexpr bool IsValid() const {
		return mn.x <= mx.x && mn.y <= mx.y && mn.z <= mx.z;
	}

	constexpr Vec3f Centroid() const {
		return (mn + mx) * 0.5f;
	}

	static constexpr float SurfaceArea(const Vec3f& bmn, const Vec3f& bmx) {
		const Vec3f d = bmx - bmn;
		if (d.x <= 0.0f && d.y <= 0.0f && d.z <= 0.0f) return 0.0f;
		return 2.0f * (d.x * d.y + d.x * d.z + d.y * d.z);
	}

	constexpr float SurfaceArea() const {
		return SurfaceArea(mn, mx);
	}

	static constexpr float OverlapArea(const Vec3f& a_mn, const Vec3f& a_mx,
		const Vec3f& b_mn, const Vec3f& b_mx) {
		const Vec3f ov_mn = Max(a_mn, b_mn);
		const Vec3f ov_mx = Min(a_mx, b_mx);
		if (ov_mn.x >= ov_mx.x || ov_mn.y >= ov_mx.y || ov_mn.z >= ov_mx.z) {
			return 0.0f;
		}
		return SurfaceArea(ov_mn, ov_mx);
	}
};

} // namespace dg4
