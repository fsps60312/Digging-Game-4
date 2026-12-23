#pragma once

#include "assets/mesh_primitives.hpp"
#include "core/math.hpp"
#include "physics/collision_world.hpp"
#include "physics/rigid_body.hpp"
#include "world/pod/pod_controls.hpp"

#include <optional>
#include <vector>

namespace dg4 {

// Context passed from Pod to Track/Gear physics (replaces CSRT's PodInterface circular pointer web).
struct PodPoseRef {
	RigidBody* body_rb = nullptr;
	Mat4d mat_t;
	Mat4d mat_z;
	Mat4d mat_y;
};

struct GearDebugSample {
	Vec3d position{ 0.0, 0.0, 0.0 };
	Vec3d anchor_position{ 0.0, 0.0, 0.0 };
	Vec3d react_force{ 0.0, 0.0, 0.0 };
	Vec3d contact_point{ 0.0, 0.0, 0.0 };
	Vec3d contact_normal{ 0.0, 0.0, 0.0 };
	double radius = 0.2;
	bool on_ground = false;
	bool colliding = false;
};

class PodTrack {
public:
	PodTrack(const Vec3d& offset, const PodPoseRef& initial_pose);

	void ResetToPose(const PodPoseRef& pose, const Vec3d& initial_vel = Vec3d(0.0));
	void ResetForces();
	void ComputeForces(const PodPoseRef& pose);
	double GetMaxSafeDt(double max_dt) const;
	void UpdateVelocity(double secs, const PodControlInput& input, const PodStats& stats);
	void UpdatePosition(double secs, const PodPoseRef& pose, const ICollisionWorld& world);
	void UpdateShowcase(double secs, const PodPoseRef& pose, double cycle_speed);

	void ApplyTranslate(const Vec3d& offset, const PodPoseRef& pose);

	bool IsOnGround() const;
	bool IsAnyGearOnGround() const;
	Vec3d GetTotalReactForce(const PodPoseRef& pose) const;
	std::optional<Vec2i> CollideFrontCell() const;
	void CollectDebugSamples(const PodPoseRef& pose, std::vector<GearDebugSample>& out) const;

	void EmitTriangles(std::vector<Triangle>& dst, const PodPoseRef& pose, const PodMaterialIds& mtls) const;

private:
	struct Gear {
		RigidBody rb;
		Vec3d relative_position;
		double radius = 0.2;
		double suspension_hardness = 10.0;
		double mass = 0.02;
		double on_ground_countdown = 0.0;
		double back_to_track_dv = 0.0;
		Mat4d pre_matrix_y = Mat4d::Identity();
		std::optional<Vec2i> collided_cell;
		Vec3d last_contact_point{ 0.0, 0.0, 0.0 };
		Vec3d last_contact_normal{ 0.0, 0.0, 0.0 };
		std::vector<Triangle> local_tris;

		Vec3d GetDefaultPosition(const PodPoseRef& pose) const;
		Vec3d GetReactForce(const PodPoseRef& pose) const;
	};

	static Vec3d GearToSubchainVector(const Gear& a, const Gear& b, const Mat4d& mat_y);
	static double ComputeChainLength(const std::vector<Gear>& gears, const Mat4d& mat_y);
	static Vec3d ComputeToothPosition(const std::vector<Gear>& gears, const Mat4d& mat_y, double ratio);

	void ResolveGearCollisions(Gear& g, const PodPoseRef& pose, const ICollisionWorld& world);

	std::vector<Gear> gears_;
	std::vector<size_t> ground_gear_indices_;
	size_t front_gear_index_ = 5;

	int tooth_count_ = 0;
	std::vector<Triangle> tooth_tris_;

	double track_cycle_speed_ = 1.0;
	double track_cycle_position_ = 0.0;
};

class PodTracks {
public:
	PodTracks(const Vec3d& offset, const PodPoseRef& initial_pose);

	void ResetToPose(const PodPoseRef& pose, const Vec3d& initial_vel = Vec3d(0.0));
	void ResetForces();
	void ComputeForces(const PodPoseRef& pose);
	double GetMaxSafeDt(double max_dt) const;
	void UpdateVelocity(double secs, const PodControlInput& input, const PodStats& stats);
	void UpdatePosition(double secs, const PodPoseRef& pose, const ICollisionWorld& world);
	void UpdateShowcase(double secs, const PodPoseRef& pose, double cycle_speed);

	void ApplyTranslate(const Vec3d& offset, const PodPoseRef& pose);

	bool IsOnGround() const;
	Vec3d GetTotalReactForce(const PodPoseRef& pose) const;
	std::optional<Vec2i> CollideFrontCell() const;
	void CollectDebugSamples(const PodPoseRef& pose, std::vector<GearDebugSample>& out) const;

	void EmitTriangles(std::vector<Triangle>& dst, const PodPoseRef& pose, const PodMaterialIds& mtls) const;

private:
	PodTrack left_track_;
	PodTrack right_track_;
};

} // namespace dg4
