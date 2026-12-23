#pragma once

#include "core/constants.hpp"
#include "core/math.hpp"

#include <algorithm>
#include <cmath>

namespace dg4 {

// Double-precision 2.5D rigid body (XY translation + Z-axis rotation) matching CSRT's physics solver.
class RigidBody {
public:
	Vec3d position{ 0.0, 0.0, 0.0 };
	Vec3d velocity{ 0.0, 0.0, 0.0 };
	Vec3d force{ 0.0, 0.0, 0.0 };

	double theta = 0.0;
	double omega = 0.0;
	double alpha = 0.0; // net torque around +Z

	// Previous substep state for trapezoidal integration & collision rollback
	Vec3d prev_position{ 0.0, 0.0, 0.0 };
	Vec3d prev_velocity{ 0.0, 0.0, 0.0 };
	double prev_theta = 0.0;
	double prev_omega = 0.0;

	double mass = 1.0;
	double moment_of_inertia = (1.0 / 6.0) * 10.0;

	void ResetForces();
	double GetMaxSafeDt(double max_dt, double max_step) const;
	void UpdateVelocity(double secs);
	void UpdatePosition(double secs);
	void RollbackPosition();
	Vec3d GetVelocityAt(const Vec3d& relative_position) const;
};

} // namespace dg4
