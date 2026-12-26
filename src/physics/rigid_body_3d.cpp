#include "physics/rigid_body_3d.hpp"

#include <algorithm>
#include <cmath>

namespace dg4 {

void RigidBody3D::SetMassAndInertia(double m, const Vec3d& inertia_xyz) {
	mass = m;
	inv_mass = (m > 1e-12) ? (1.0 / m) : 0.0;
	inertia_local = inertia_xyz;
	inv_inertia_local = Vec3d(
		inertia_xyz.x > 1e-12 ? (1.0 / inertia_xyz.x) : 0.0,
		inertia_xyz.y > 1e-12 ? (1.0 / inertia_xyz.y) : 0.0,
		inertia_xyz.z > 1e-12 ? (1.0 / inertia_xyz.z) : 0.0
	);
}

Vec3d RigidBody3D::ApplyInvInertiaWorld(const Vec3d& world_vec) const {
	if (inv_mass <= 0.0) return Vec3d(0.0);
	const Vec3d local = orientation.Conjugate().RotateVec(world_vec);
	const Vec3d scaled(
		local.x * inv_inertia_local.x,
		local.y * inv_inertia_local.y,
		local.z * inv_inertia_local.z
	);
	return orientation.RotateVec(scaled);
}

Vec3d RigidBody3D::GetVelocityAtWorldPoint(const Vec3d& world_pt) const {
	return velocity + Cross(angular_velocity, world_pt - position);
}

void RigidBody3D::ApplyImpulseAtPoint(const Vec3d& impulse, const Vec3d& world_pt) {
	if (inv_mass <= 0.0) return;
	if (sleeping) Wake();
	velocity += impulse * inv_mass;
	angular_velocity += ApplyInvInertiaWorld(Cross(world_pt - position, impulse));
}

void RigidBody3D::IntegrateVelocity(double dt, const Vec3d& gravity, double linear_damping, double angular_damping) {
	if (sleeping || inv_mass <= 0.0 || dt <= 0.0) return;

	velocity += gravity * dt;

	// Body-frame Euler gyroscopic term: I * dw/dt + w x (I * w) = 0
	const Vec3d wb = orientation.Conjugate().RotateVec(angular_velocity);
	const Vec3d iwb(inertia_local.x * wb.x, inertia_local.y * wb.y, inertia_local.z * wb.z);
	const Vec3d gyro = Cross(wb, iwb);
	Vec3d wb_next(
		wb.x - gyro.x * inv_inertia_local.x * dt,
		wb.y - gyro.y * inv_inertia_local.y * dt,
		wb.z - gyro.z * inv_inertia_local.z * dt
	);
	// Clamp extreme angular velocity for numerical robustness
	const double w_len = Length(wb_next);
	constexpr double kMaxOmega = 45.0;
	if (w_len > kMaxOmega) {
		wb_next *= (kMaxOmega / w_len);
	}
	angular_velocity = orientation.RotateVec(wb_next);

	const double lin_damp = std::exp(-std::max(0.0, linear_damping) * dt);
	const double ang_damp = std::exp(-std::max(0.0, angular_damping) * dt);
	velocity *= lin_damp;
	angular_velocity *= ang_damp;

	const double v_len = Length(velocity);
	constexpr double kMaxSpeed = 160.0;
	if (v_len > kMaxSpeed) {
		velocity *= (kMaxSpeed / v_len);
	}
}

void RigidBody3D::IntegratePosition(double dt) {
	if (sleeping || inv_mass <= 0.0 || dt <= 0.0) return;

	position += velocity * dt;
	const double w_len = Length(angular_velocity);
	if (w_len > 1e-12) {
		const Quatd dq = Quatd::FromAxisAngle(angular_velocity / w_len, w_len * dt);
		orientation = (dq * orientation).Normalized();
	}
}

} // namespace dg4
