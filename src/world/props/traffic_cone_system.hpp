#pragma once

#include "assets/mesh_primitives.hpp"
#include "core/math.hpp"
#include "physics/collision_world.hpp"
#include "physics/rigid_body_3d.hpp"
#include "render/render_scene.hpp"
#include "world/props/guard_rail_system.hpp"
#include "world/terrain/world_grid.hpp"

#include <cstdint>
#include <vector>

namespace dg4 {

class Pod;

// Genuine 3D smashable traffic cones simulated with double-precision 6-DOF rigid-body dynamics
// and a Sequential Impulse (PGS) solver supporting:
//   - weighted square rubber base + hollow PVC frustum analytical inertia
//   - exact 3D ground shelf, terrain block slab (including dug holes), & Danger Sign collisions
//   - exact 3D Pod hull + drill + track collisions with bounded recoil
//   - cone-vs-cone 3D chain-reaction bowling & Coulomb friction
//   - sleeping hysteresis so idle boundary cones incur zero substep overhead at spawn
class TrafficConeSystem {
public:
	static constexpr double kBaseHalf    = 0.62;
	static constexpr double kBaseHeight  = 0.18;
	static constexpr double kTotalHeight = 1.92;
	static constexpr double kConeRBot    = 0.44;
	static constexpr double kConeRTop    = 0.12;
	static constexpr double kBaseMass    = 0.080;
	static constexpr double kConeMass    = 0.032;

	struct TrafficCone {
		RigidBody3D rb;
		Vec3d spawn_base_pos{ 0.0, 0.0, 0.0 };
		double max_displacement = 0.0;
		double max_tilt_rad = 0.0;
		int pod_hits = 0;
		int cone_hits = 0;
	};

	TrafficConeSystem();

	void RegisterMaterials(RenderScene& scene);
	void Clear() { cones_.clear(); }

	// Places 5 staggered cones beyond each boundary Danger Sign on indestructible Ground.
	void SpawnDefaultBoundaryCones(double ground_y);
	void AddCone(const Vec3d& base_center_pos, bool start_sleeping = true);

	// Adaptive substep limiter: returns max_dt immediately when every cone is asleep.
	double GetMaxSafeDt(double max_dt) const;

	// Advances all 3D traffic cones for one synchronized substep.
	void Step(double dt, Pod& pod, const ICollisionWorld& terrain,
		const std::vector<GuardRailSystem::Box3D>& extra_colliders = {});

	void EmitTriangles(std::vector<Triangle>& dst, const XYBounds& visible) const;

	std::vector<TrafficCone>& Cones() { return cones_; }
	const std::vector<TrafficCone>& Cones() const { return cones_; }
	size_t Count() const { return cones_.size(); }
	double ComHeight() const { return com_height_; }
	double GroundY() const { return ground_y_; }
	void SetGroundY(double ground_y) { ground_y_ = ground_y; }

private:
	struct SupportPoint {
		Vec3d local_pos; // relative to center of mass
		double friction = 0.5;
		double radius = 0.0; // optional capsule/corner contact padding
	};

	void BuildMeshAndInertia();
	void BuildSupportPoints();

	std::vector<TrafficCone> cones_;
	std::vector<Triangle> local_tris_;
	std::vector<int32_t> tri_slots_; // 0=rubber, 1=orange, 2=white
	std::vector<SupportPoint> support_points_;

	int32_t mtl_rubber_ = 0;
	int32_t mtl_orange_ = 0;
	int32_t mtl_white_  = 0;

	double com_height_ = 0.287;
	Vec3d inertia_local_{ 0.03, 0.02, 0.03 };
	double ground_y_ = -24.0;
};

} // namespace dg4
