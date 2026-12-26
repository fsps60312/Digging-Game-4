#pragma once

#include "assets/mesh_primitives.hpp"
#include "core/math.hpp"
#include "physics/collision_world.hpp"
#include "render/render_scene.hpp"
#include "world/terrain/world_grid.hpp"

#include <cstdint>
#include <vector>

namespace dg4 {

// Procedural 3D L-shaped industrial steel guardrail placed at both ends of the main map.
// Leg 1 runs longitudinally along the rear shoulder (z = -4.4) from each Danger Sign past the
// 5 traffic cones; Leg 2 turns 90 degrees across the entire road slab (z in [-4.4, +2.35]) to
// physically block driving so the player must fly over it.
class GuardRailSystem {
public:
	static constexpr double kLeg1StartOffsetX = 2.60;   // right beside Danger Sign (x = +/-305.6)
	static constexpr double kLeg1EndOffsetX   = 21.00;  // turn corner at x = +/-324.0
	static constexpr double kLeg1Z            = -4.40;
	static constexpr double kLeg2EndZ         = 2.35;
	static constexpr double kRailHeight       = 3.70;

	struct Box3D {
		Vec3d min;
		Vec3d max;
	};

	void RegisterMaterials(RenderScene& scene);
	void Clear();
	void SpawnDefaultBoundaryGuardRails(double ground_y);

	void EmitTriangles(std::vector<Triangle>& dst, const XYBounds& visible) const;

	const std::vector<StaticBox2D>& BlockingObstacles2D() const { return blocking_obstacles_2d_; }
	const std::vector<Box3D>& Colliders3D() const { return colliders_3d_; }
	size_t TriangleCount() const { return right_tris_.size() + left_tris_.size(); }

private:
	struct TaggedTri {
		Triangle tri;
		int32_t slot = 0; // 0=steel, 1=dark, 2=yellow, 3=black, 4=white, 5=amber
	};

	void BuildSingleSide(std::vector<TaggedTri>& out, double sign_dir, double sign_x, double ground_y);

	std::vector<TaggedTri> right_tris_;
	std::vector<TaggedTri> left_tris_;
	std::vector<StaticBox2D> blocking_obstacles_2d_;
	std::vector<Box3D> colliders_3d_;

	double right_min_x_ = 0.0, right_max_x_ = 0.0;
	double left_min_x_ = 0.0, left_max_x_ = 0.0;
	double min_y_ = 0.0, max_y_ = 0.0;

	int32_t mtl_steel_  = 0;
	int32_t mtl_dark_   = 0;
	int32_t mtl_yellow_ = 0;
	int32_t mtl_black_  = 0;
	int32_t mtl_white_  = 0;
	int32_t mtl_amber_  = 0;
};

} // namespace dg4
