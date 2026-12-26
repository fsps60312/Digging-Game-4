#pragma once

#include "assets/mesh_primitives.hpp"
#include "core/events.hpp"
#include "core/math.hpp"
#include "core/rng.hpp"
#include "physics/collision_world.hpp"
#include "physics/rigid_body.hpp"
#include "render/render_scene.hpp"
#include "world/pod/pod_controls.hpp"
#include "world/pod/pod_drill.hpp"
#include "world/pod/pod_propeller.hpp"
#include "world/pod/pod_tracks.hpp"

#include <optional>
#include <vector>

namespace dg4 {

class Pod {
public:
	explicit Pod(const PodStats& stats = PodStats{});

	void RegisterMaterials(RenderScene& scene);
	void SetLivery(RenderScene& scene, PodLivery livery);
	PodLivery Livery() const { return livery_; }

	// Resets body, tracks, propeller, drill, and digging state cleanly to an arbitrary initial pose.
	void ResetPose(const Vec3d& pos, const Vec3d& vel = Vec3d(0.0),
		double theta = 0.0, double omega = 0.0, bool facing_left = false);

	// Kinematic showcase update (no gravity/terrain physics) for 3D asset inspection.
	void UpdateShowcase(double secs, bool spin_propeller, double drill_fold_target,
		double track_cycle_speed, bool facing_left);

	// 4-phase adaptive physics interface
	void ResetForces();
	void ComputeForces(const PodControlInput& input);
	double GetMaxSafeDt(double max_dt) const;
	void UpdateVelocity(double secs, const PodControlInput& input);
	void UpdatePosition(double secs, const PodControlInput& input,
		ICollisionWorld& world, WorldEvents& events, Rng& rng);

	// Rendering extraction
	void EmitTriangles(std::vector<Triangle>& dst) const;
	void EmitLights(RenderScene& scene, double fill_scale = 1.0) const;
	void EmitHeadlights(RenderScene& scene) const;

	// Inspection & telemetry (used by CameraController, HUD, and unit tests)
	const RigidBody& Body() const { return body_rb_; }
	RigidBody& Body() { return body_rb_; }
	double FacingYaw() const { return rotation_y_; }
	Mat4d WorldTransform() const { return MatrixT() * MatrixZ() * MatrixY(); }
	const PodStats& Stats() const { return stats_; }
	PodStats& Stats() { return stats_; }
	bool IsOnGround() const;
	bool IsStableOnGround() const;
	bool IsDigging() const { return digging_cell_.has_value(); }
	std::optional<Vec2i> DiggingCell() const { return digging_cell_; }
	Vec3d TotalForce() const;
	void CollectGearDebugSamples(std::vector<GearDebugSample>& out) const;
	bool HasLastBodyContact() const { return has_last_body_contact_; }
	Vec3d LastBodyContactPoint() const { return last_body_contact_point_; }
	Vec3d LastBodyContactNormal() const { return last_body_contact_normal_; }
	double PropellerOmega() const { return propeller_.GetOmega(); }
	double PropellerFoldState() const { return propeller_.GetFoldState(); }
	double DrillFoldState() const { return drill_.GetFoldState(); }

private:
	enum class DigIntention { None, Left, Right, Down };

	PodPoseRef CurrentPose();
	PodPoseRef CurrentPose() const;
	Mat4d MatrixT() const;
	Mat4d MatrixZ() const;
	Mat4d MatrixY() const;

	double GetCorrectiveAlpha() const;
	Vec3d GetBodyExternalForce() const;
	DigIntention ComputeDigIntention(const PodControlInput& input);
	void UpdateDigging(double secs, const PodControlInput& input, ICollisionWorld& world, WorldEvents& events, Rng& rng);
	void UpdateExhaust(double secs, WorldEvents& events, Rng& rng);
	void ResolveBodyBlockCollisions(const ICollisionWorld& world, WorldEvents& events);
	void ApplyTranslate(const Vec3d& offset);

	PodStats stats_;
	RigidBody body_rb_;
	double rotation_y_ = 0.0;
	double desired_rotation_y_ = 0.0;
	double on_ground_counter_ = 0.0;

	PodPropeller propeller_;
	PodDrill drill_;
	PodTracks tracks_;

	std::optional<Vec2i> digging_cell_;
	DigDirection digging_dir_ = DigDirection::Down;

	// Per-instance particle spawn accumulators (no static locals!)
	double gravel_accum_ = 0.0;
	double fume_accum_ = 0.0;

	std::vector<Triangle> body_local_tris_;
	PodLivery livery_ = PodLivery::DeepEarthAmber;
	PodMaterialIds mtls_;

	bool has_last_body_contact_ = false;
	Vec3d last_body_contact_point_{ 0.0, 0.0, 0.0 };
	Vec3d last_body_contact_normal_{ 0.0, 0.0, 0.0 };
};

} // namespace dg4
