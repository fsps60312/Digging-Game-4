#include "physics/rigid_body.hpp"

namespace dg4 {

void RigidBody::ResetForces() {
	force = Vec3d(0.0);
	alpha = 0.0;
}

double RigidBody::GetMaxSafeDt(double max_dt, double max_step) const {
	const double v_len = Length(velocity);
	const double a_len = Length(force / mass);
	if (v_len * max_dt + 0.5 * a_len * max_dt * max_dt <= max_step) {
		return max_dt;
	}
	double dt = max_dt;
	if (a_len > 1e-12) {
		dt = (-v_len + std::sqrt(v_len * v_len + 2.0 * a_len * max_step)) / a_len;
	} else if (v_len > 1e-12) {
		dt = max_step / v_len;
	}
	return std::min(max_dt, dt);
}

void RigidBody::UpdateVelocity(double secs) {
	prev_velocity = velocity;
	prev_omega = omega;
	velocity += (force / mass) * secs;
	omega += (alpha / moment_of_inertia) * secs;
}

void RigidBody::UpdatePosition(double secs) {
	prev_position = position;
	prev_theta = theta;
	position += (prev_velocity + velocity) * (0.5 * secs);
	theta = std::fmod(theta + (prev_omega + omega) * (0.5 * secs), constants::kTwoPi);
}

void RigidBody::RollbackPosition() {
	position = prev_position;
	theta = prev_theta;
}

Vec3d RigidBody::GetVelocityAt(const Vec3d& relative_position) const {
	const Mat4d rot = Rotate(Vec3d(0.0, 0.0, 1.0), theta);
	return velocity + Cross(TransformDirection(rot, relative_position), Vec3d(0.0, 0.0, -1.0)) * omega;
}

} // namespace dg4
