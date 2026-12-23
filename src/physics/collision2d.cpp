#include "physics/collision2d.hpp"

#include <algorithm>
#include <cfloat>
#include <cmath>

namespace dg4 {

namespace {

inline double LengthSq2(const Vec2d& v) {
	return v.x * v.x + v.y * v.y;
}

} // namespace

bool IntersectCircleAabb(
	const Vec2d& center,
	double radius,
	const Vec2d& box_min,
	const Vec2d& box_max,
	Contact2D& out_contact) {

	if (box_min.x >= box_max.x || box_min.y >= box_max.y || radius <= 0.0) {
		return false;
	}

	const double qx = Clamp(center.x, box_min.x, box_max.x);
	const double qy = Clamp(center.y, box_min.y, box_max.y);
	const Vec2d closest(qx, qy);
	const Vec2d diff = center - closest;
	const double dist_sq = LengthSq2(diff);

	if (dist_sq >= radius * radius) {
		return false;
	}

	const bool clamped_x = (center.x < box_min.x || center.x > box_max.x);
	const bool clamped_y = (center.y < box_min.y || center.y > box_max.y);

	if (dist_sq > 1e-18) {
		const double dist = std::sqrt(dist_sq);
		out_contact.normal = diff / dist;
		out_contact.point = closest;
		out_contact.penetration = radius - dist;
		out_contact.is_corner = clamped_x && clamped_y;
		if (clamped_x && !clamped_y) {
			out_contact.block_face_axis = 0;
			out_contact.block_face_sign = (diff.x > 0.0) ? 1 : -1;
		} else if (!clamped_x && clamped_y) {
			out_contact.block_face_axis = 1;
			out_contact.block_face_sign = (diff.y > 0.0) ? 1 : -1;
		} else {
			out_contact.block_face_axis = -1;
			out_contact.block_face_sign = 0;
		}
		return true;
	}

	// Circle center is inside the AABB: push out along nearest face
	const double d_left   = center.x - box_min.x;
	const double d_right  = box_max.x - center.x;
	const double d_bottom = center.y - box_min.y;
	const double d_top    = box_max.y - center.y;

	double best = d_left;
	out_contact.normal = Vec2d(-1.0, 0.0);
	out_contact.point = Vec2d(box_min.x, center.y);
	out_contact.block_face_axis = 0;
	out_contact.block_face_sign = -1;

	if (d_right < best) {
		best = d_right;
		out_contact.normal = Vec2d(1.0, 0.0);
		out_contact.point = Vec2d(box_max.x, center.y);
		out_contact.block_face_axis = 0;
		out_contact.block_face_sign = 1;
	}
	if (d_bottom < best) {
		best = d_bottom;
		out_contact.normal = Vec2d(0.0, -1.0);
		out_contact.point = Vec2d(center.x, box_min.y);
		out_contact.block_face_axis = 1;
		out_contact.block_face_sign = -1;
	}
	if (d_top < best) {
		best = d_top;
		out_contact.normal = Vec2d(0.0, 1.0);
		out_contact.point = Vec2d(center.x, box_max.y);
		out_contact.block_face_axis = 1;
		out_contact.block_face_sign = 1;
	}
	out_contact.penetration = best + radius;
	out_contact.is_corner = false;
	return true;
}

bool IntersectObbAabb(
	const Vec2d& obb_center,
	const Vec2d& obb_half_extents,
	double obb_theta,
	const Vec2d& box_min,
	const Vec2d& box_max,
	Contact2D& out_contact,
	unsigned int blocked_face_mask) {

	if (box_min.x >= box_max.x || box_min.y >= box_max.y) {
		return false;
	}

	const Vec2d box_center = (box_min + box_max) * 0.5;
	const Vec2d box_half = (box_max - box_min) * 0.5;
	const Vec2d delta = obb_center - box_center;

	const double c = std::cos(obb_theta);
	const double s = std::sin(obb_theta);
	const Vec2d u(c, s);    // OBB local +X
	const Vec2d v(-s, c);   // OBB local +Y

	const Vec2d axes[4] = {
		Vec2d(1.0, 0.0), // 0: Block X
		Vec2d(0.0, 1.0), // 1: Block Y
		u,               // 2: OBB local X
		v                // 3: OBB local Y
	};

	double min_overlap = DBL_MAX;
	int best_axis = -1;
	Vec2d best_normal(0.0, 0.0);

	// First pass: check all 4 SAT axes for separation, and track minimum valid MTV
	double overlaps[4]{};
	Vec2d oriented_normals[4]{};
	bool blocked[4]{};

	for (int i = 0; i < 4; ++i) {
		const Vec2d& a = axes[i];
		const double dist = Dot(delta, a);
		const double r_obb = std::abs(Dot(u, a)) * obb_half_extents.x + std::abs(Dot(v, a)) * obb_half_extents.y;
		const double r_box = std::abs(a.x) * box_half.x + std::abs(a.y) * box_half.y;
		const double overlap = (r_obb + r_box) - std::abs(dist);
		if (overlap <= 0.0) {
			return false; // Separating axis found
		}

		const double sign = (dist >= 0.0) ? 1.0 : -1.0;
		const Vec2d n = a * sign; // points from Block toward OBB
		overlaps[i] = overlap;
		oriented_normals[i] = n;

		// Suppress internal-edge block faces shielded by an adjacent solid block
		if (i == 0) {
			blocked[i] = (sign < 0.0) ? ((blocked_face_mask & 1u) != 0u) : ((blocked_face_mask & 2u) != 0u);
		} else if (i == 1) {
			blocked[i] = (sign < 0.0) ? ((blocked_face_mask & 4u) != 0u) : ((blocked_face_mask & 8u) != 0u);
		}
	}

	// Slightly prefer block-axis MTV when tied within numerical epsilon so flat slides stay axis-aligned
	constexpr double kAxisTieEps = 1e-6;
	for (int i = 0; i < 4; ++i) {
		if (blocked[i]) continue;
		const double effective = (i >= 2) ? (overlaps[i] + kAxisTieEps) : overlaps[i];
		if (effective < min_overlap) {
			min_overlap = overlaps[i];
			best_axis = i;
			best_normal = oriented_normals[i];
		}
	}
	// Fallback if all candidate axes were somehow masked (e.g. completely enclosed inside solid rock)
	if (best_axis < 0) {
		for (int i = 0; i < 4; ++i) {
			if (overlaps[i] < min_overlap) {
				min_overlap = overlaps[i];
				best_axis = i;
				best_normal = oriented_normals[i];
			}
		}
	}

	out_contact.normal = best_normal;
	out_contact.penetration = min_overlap;
	out_contact.is_corner = false;

	if (best_axis < 2) {
		// MTV is a Block face normal: find deepest OBB corner(s) and clip against the block face
		out_contact.block_face_axis = best_axis;
		out_contact.block_face_sign = (best_normal[best_axis] > 0.0) ? 1 : -1;

		const Vec2d obb_corners[4] = {
			obb_center - u * obb_half_extents.x - v * obb_half_extents.y,
			obb_center + u * obb_half_extents.x - v * obb_half_extents.y,
			obb_center + u * obb_half_extents.x + v * obb_half_extents.y,
			obb_center - u * obb_half_extents.x + v * obb_half_extents.y,
		};

		double min_proj = DBL_MAX;
		for (const Vec2d& pt : obb_corners) {
			min_proj = std::min(min_proj, Dot(pt, best_normal));
		}

		// Collect deepest vertex or both vertices of a parallel incident edge
		constexpr double kSupportEps = 1e-4;
		Vec2d deepest[2];
		int count = 0;
		for (const Vec2d& pt : obb_corners) {
			if (Dot(pt, best_normal) <= min_proj + kSupportEps && count < 2) {
				deepest[count++] = pt;
			}
		}

		Vec2d contact_pt = deepest[0];
		if (count == 2) {
			// Clip incident OBB edge to the block face's tangent span
			const int tan_axis = 1 - best_axis;
			const double t0 = Clamp(deepest[0][tan_axis], box_min[tan_axis], box_max[tan_axis]);
			const double t1 = Clamp(deepest[1][tan_axis], box_min[tan_axis], box_max[tan_axis]);
			contact_pt[tan_axis] = 0.5 * (t0 + t1);
			contact_pt[best_axis] = (out_contact.block_face_sign > 0) ? box_max[best_axis] : box_min[best_axis];
		} else {
			// Single OBB vertex hitting block face: project onto face plane
			contact_pt[best_axis] = (out_contact.block_face_sign > 0) ? box_max[best_axis] : box_min[best_axis];
			const int tan_axis = 1 - best_axis;
			contact_pt[tan_axis] = Clamp(contact_pt[tan_axis], box_min[tan_axis], box_max[tan_axis]);
		}
		out_contact.point = contact_pt;
	} else {
		// MTV is an OBB edge normal: a Block corner (or block edge) is poking into the OBB perimeter!
		out_contact.block_face_axis = -1;
		out_contact.block_face_sign = 0;
		out_contact.is_corner = true;

		const Vec2d box_corners[4] = {
			Vec2d(box_min.x, box_min.y),
			Vec2d(box_max.x, box_min.y),
			Vec2d(box_max.x, box_max.y),
			Vec2d(box_min.x, box_max.y),
		};

		double max_proj = -DBL_MAX;
		for (const Vec2d& pt : box_corners) {
			max_proj = std::max(max_proj, Dot(pt, best_normal));
		}

		constexpr double kSupportEps = 1e-4;
		Vec2d deepest[2];
		int count = 0;
		for (const Vec2d& pt : box_corners) {
			if (Dot(pt, best_normal) >= max_proj - kSupportEps && count < 2) {
				deepest[count++] = pt;
			}
		}

		if (count == 2) {
			// Clip incident block edge against OBB face tangent span
			const Vec2d tan_dir = (best_axis == 2) ? v : u;
			const double tan_half = (best_axis == 2) ? obb_half_extents.y : obb_half_extents.x;
			const double t0 = Clamp(Dot(deepest[0] - obb_center, tan_dir), -tan_half, tan_half);
			const double t1 = Clamp(Dot(deepest[1] - obb_center, tan_dir), -tan_half, tan_half);
			const double t_mid = 0.5 * (t0 + t1);
			const double n_off = 0.5 * (Dot(deepest[0] - obb_center, best_normal) +
			                            Dot(deepest[1] - obb_center, best_normal));
			out_contact.point = obb_center + tan_dir * t_mid + best_normal * n_off;
		} else {
			out_contact.point = deepest[0];
		}
	}

	return true;
}

} // namespace dg4
