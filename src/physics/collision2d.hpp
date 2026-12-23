#pragma once

#include "core/math.hpp"

namespace dg4 {

struct Contact2D {
	Vec2d normal{ 0.0, 0.0 };      // Unit normal pointing from AABB toward Circle/OBB
	Vec2d point{ 0.0, 0.0 };       // Contact point in world XY
	double penetration = 0.0;      // Positive overlap depth along normal
	bool is_corner = false;        // True when closest point on AABB is a corner (both axes clamped)
	int block_face_axis = -1;      // 0 = X face, 1 = Y face, -1 = OBB axis (block corner hitting OBB edge)
	int block_face_sign = 0;       // +1 or -1 along block_face_axis
};

// Exact full-perimeter 2D Circle vs. Axis-Aligned Box intersection.
// Handles all 360 degrees of the circle perimeter (faces and diagonal corners).
bool IntersectCircleAabb(
	const Vec2d& center,
	double radius,
	const Vec2d& box_min,
	const Vec2d& box_max,
	Contact2D& out_contact);

// Exact full-perimeter 2D Oriented Rectangle (OBB) vs. Axis-Aligned Box intersection via SAT + clipping.
// Handles vertex-vs-face, edge-vs-edge, and block-corner-vs-OBB-edge-interior contacts.
// `blocked_face_mask` optionally suppresses internal-edge MTV axes (bit 0: -X, bit 1: +X, bit 2: -Y, bit 3: +Y).
bool IntersectObbAabb(
	const Vec2d& obb_center,
	const Vec2d& obb_half_extents,
	double obb_theta,
	const Vec2d& box_min,
	const Vec2d& box_max,
	Contact2D& out_contact,
	unsigned int blocked_face_mask = 0u);

} // namespace dg4
