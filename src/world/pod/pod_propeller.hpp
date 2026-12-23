#pragma once

#include "assets/mesh_primitives.hpp"
#include "core/math.hpp"
#include "physics/rigid_body.hpp"
#include "world/pod/pod_controls.hpp"

#include <vector>

namespace dg4 {

class PodPropeller {
public:
	explicit PodPropeller(const Mat4d& local_mount);

	void Reset() { omega_ = 0.0; fold_state_ = 0.0; default_fold_state_ = false; }
	double GetLiftForce(const RigidBody& body_rb) const;
	double GetOmega() const { return omega_; }
	double GetFoldState() const { return fold_state_; }
	void SetDefaultFoldState(bool fold) { default_fold_state_ = fold; }

	void UpdateVelocity(double secs, const PodControlInput& input, const PodStats& stats, const RigidBody& body_rb);
	void UpdatePosition(double secs, const PodControlInput& input, const PodStats& stats, double corrective_alpha);

	void EmitTriangles(std::vector<Triangle>& dst, const Mat4d& body_transform, const PodMaterialIds& mtls) const;

private:
	struct Blade {
		double cycle_angle = 0.0;
		double turn_down_angle = 0.0;
		std::vector<Triangle> local_tris;
	};

	struct BladeSet {
		double radius = 2.0;
		double height = 1.0;
		bool reversed = false;
		double speed_ratio = 1.0;
		double theta = 0.0;
		std::vector<Blade> blades;
	};

	static double AirFriction(double air_speed);
	static double DownwardSpeed(const RigidBody& body_rb);

	Mat4d mount_transform_;
	std::vector<BladeSet> bladesets_;
	std::vector<Triangle> pole_tris_;
	Mat4d pole_local_transform_;

	double omega_ = 0.0;
	double fold_state_ = 0.0;
	bool default_fold_state_ = false;
	double height_ = 0.0;
	double max_height_ = 0.0;
};

} // namespace dg4
