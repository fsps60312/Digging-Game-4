#include "test_harness.hpp"

#include "core/constants.hpp"
#include "physics/collision2d.hpp"

#include <cmath>
#include <iostream>

namespace dg4_test {

using namespace dg4;

void TestFullPerimeterCollision2D() {
	std::cout << "[TEST] Full-Perimeter 2D Circle, OBB & Rounded-Roof vs AABB Collision...\n";

	// 1. Circle vs AABB at 45-degree diagonal corner (missed by old 4-cardinal-point check)
	{
		Contact2D c;
		const bool hit = IntersectCircleAabb(Vec2d(6.6, 6.6), 1.0, Vec2d(0.0, 0.0), Vec2d(6.0, 6.0), c);
		EXPECT_TRUE(hit);
		EXPECT_TRUE(c.is_corner);
		EXPECT_NEAR(c.point.x, 6.0, 1e-12);
		EXPECT_NEAR(c.point.y, 6.0, 1e-12);
		EXPECT_NEAR(c.normal.x, std::sqrt(0.5), 1e-9);
		EXPECT_NEAR(c.normal.y, std::sqrt(0.5), 1e-9);
		EXPECT_NEAR(c.penetration, 1.0 - std::sqrt(0.72), 1e-9);
	}

	// 2. Circle non-overlapping just outside corner
	{
		Contact2D c;
		const bool hit = IntersectCircleAabb(Vec2d(6.8, 6.8), 1.0, Vec2d(0.0, 0.0), Vec2d(6.0, 6.0), c);
		EXPECT_TRUE(!hit);
	}

	// 3. OBB edge interior poked by a block corner (missed by old 8-sample-point check)
	{
		Contact2D c;
		const double theta = -30.0 * constants::kDegToRad;
		const Vec2d u(std::cos(theta), std::sin(theta));
		const Vec2d v(-std::sin(theta), std::cos(theta));
		const Vec2d center = Vec2d(6.0, 6.0) + u * 0.6 + v * 1.35;
		const bool hit = IntersectObbAabb(center, Vec2d(1.5, 1.5), theta, Vec2d(0.0, 0.0), Vec2d(6.0, 6.0), c);
		EXPECT_TRUE(hit);
		EXPECT_TRUE(c.is_corner);
		EXPECT_NEAR(c.point.x, 6.0, 1e-9);
		EXPECT_NEAR(c.point.y, 6.0, 1e-9);
		EXPECT_NEAR(c.normal.x, v.x, 1e-9);
		EXPECT_NEAR(c.normal.y, v.y, 1e-9);
		EXPECT_NEAR(c.penetration, 0.15, 1e-9);
	}

	// 4. OBB flat-face resting on AABB top face with internal-edge mask
	{
		Contact2D c;
		const bool hit = IntersectObbAabb(Vec2d(3.0, 7.4), Vec2d(1.5, 1.5), 0.0, Vec2d(0.0, 0.0), Vec2d(6.0, 6.0), c, 3u);
		EXPECT_TRUE(hit);
		EXPECT_NEAR(c.normal.x, 0.0, 1e-12);
		EXPECT_NEAR(c.normal.y, 1.0, 1e-12);
		EXPECT_NEAR(c.penetration, 0.1, 1e-9);
		EXPECT_NEAR(c.point.x, 3.0, 1e-9);
		EXPECT_NEAR(c.point.y, 6.0, 1e-9);
	}

	// 5. Rounded-roof body pinned against a flat ceiling: zero lever arm (r x n == 0) across tilt angles
	for (double deg : { -45.0, -25.0, 0.0, 25.0, 45.0 }) {
		Contact2D c;
		const double th = deg * constants::kDegToRad;
		const bool hit = IntersectRoundedTopBodyAabb(Vec2d(3.0, 4.6), 1.5, th, Vec2d(0.0, 6.0), Vec2d(6.0, 12.0), c, 3u);
		EXPECT_TRUE(hit);
		EXPECT_NEAR(c.normal.x, 0.0, 1e-12);
		EXPECT_NEAR(c.normal.y, -1.0, 1e-12);
		EXPECT_NEAR(c.penetration, 0.1, 1e-9);
		EXPECT_NEAR(c.point.x, 3.0, 1e-9);
		EXPECT_NEAR(c.point.y, 6.0, 1e-9);
		const Vec2d rel = c.point - Vec2d(3.0, 4.6);
		const double r_cross_n = rel.x * c.normal.y - rel.y * c.normal.x;
		EXPECT_NEAR(r_cross_n, 0.0, 1e-9);
	}

	// 6. Rounded-roof curved dome vs exposed overhead block corner
	{
		Contact2D c;
		const bool hit = IntersectRoundedTopBodyAabb(Vec2d(-0.9, 5.1), 1.5, 0.0, Vec2d(0.0, 6.0), Vec2d(6.0, 12.0), c, 0u);
		EXPECT_TRUE(hit);
		EXPECT_TRUE(c.is_corner);
		EXPECT_NEAR(c.point.x, 0.0, 1e-9);
		EXPECT_NEAR(c.point.y, 6.0, 1e-9);
		EXPECT_NEAR(c.normal.x, -std::sqrt(0.5), 1e-9);
		EXPECT_NEAR(c.normal.y, -std::sqrt(0.5), 1e-9);
		EXPECT_NEAR(c.penetration, 1.5 - std::sqrt(1.62), 1e-9);
	}
}

} // namespace dg4_test
