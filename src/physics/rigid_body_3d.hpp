#pragma once

#include "core/math.hpp"

#include <cmath>

namespace dg4 {

// Unit quaternion in double precision for singularity-free 3D rigid-body orientation.
struct Quatd {
	double w = 1.0;
	double x = 0.0;
	double y = 0.0;
	double z = 0.0;

	constexpr Quatd() = default;
	constexpr Quatd(double w_, double x_, double y_, double z_) : w(w_), x(x_), y(y_), z(z_) {}

	static Quatd Identity() { return Quatd{}; }

	static Quatd FromAxisAngle(const Vec3d& axis, double angle_rad) {
		const Vec3d n = SafeNormalize(axis, Vec3d(0.0, 1.0, 0.0));
		const double half = 0.5 * angle_rad;
		const double s = std::sin(half);
		return Quatd(std::cos(half), n.x * s, n.y * s, n.z * s);
	}

	constexpr Quatd Conjugate() const { return Quatd(w, -x, -y, -z); }

	Quatd Normalized() const {
		const double len = std::sqrt(w * w + x * x + y * y + z * z);
		if (len <= 1e-15) return Quatd{};
		const double inv = 1.0 / len;
		return Quatd(w * inv, x * inv, y * inv, z * inv);
	}

	constexpr Quatd operator*(const Quatd& r) const {
		return Quatd(
			w * r.w - x * r.x - y * r.y - z * r.z,
			w * r.x + x * r.w + y * r.z - z * r.y,
			w * r.y - x * r.z + y * r.w + z * r.x,
			w * r.z + x * r.y - y * r.x + z * r.w
		);
	}

	constexpr Vec3d RotateVec(const Vec3d& v) const {
		const Vec3d qv(x, y, z);
		const Vec3d t = Cross(qv, v) * 2.0;
		return v + t * w + Cross(qv, t);
	}

	constexpr Mat4d ToMat4d() const {
		const double xx = x * x, yy = y * y, zz = z * z;
		const double xy = x * y, xz = x * z, yz = y * z;
		const double wx = w * x, wy = w * y, wz = w * z;
		return Mat4d(
			Vec4d(1.0 - 2.0 * (yy + zz), 2.0 * (xy + wz),       2.0 * (xz - wy),       0.0),
			Vec4d(2.0 * (xy - wz),       1.0 - 2.0 * (xx + zz), 2.0 * (yz + wx),       0.0),
			Vec4d(2.0 * (xz + wy),       2.0 * (yz - wx),       1.0 - 2.0 * (xx + yy), 0.0),
			Vec4d(0.0,                   0.0,                   0.0,                   1.0)
		);
	}
};

// Full double-precision 6-DOF rigid body (3D translation + unit-quaternion rotation +
// principal-axis inertia tensor with Euler gyroscopic coupling).
struct RigidBody3D {
	Vec3d position{ 0.0, 0.0, 0.0 };
	Vec3d velocity{ 0.0, 0.0, 0.0 };
	Quatd orientation{};
	Vec3d angular_velocity{ 0.0, 0.0, 0.0 }; // world-space angular velocity (rad/s)

	double mass = 1.0;
	double inv_mass = 1.0;
	Vec3d inertia_local{ 1.0, 1.0, 1.0 };
	Vec3d inv_inertia_local{ 1.0, 1.0, 1.0 };

	bool sleeping = false;
	double sleep_timer = 0.0;
	bool grounded = false;

	void SetMassAndInertia(double m, const Vec3d& inertia_xyz);
	void Wake() { sleeping = false; sleep_timer = 0.0; }

	Vec3d ApplyInvInertiaWorld(const Vec3d& world_vec) const;
	Vec3d GetVelocityAtWorldPoint(const Vec3d& world_pt) const;
	void ApplyImpulseAtPoint(const Vec3d& impulse, const Vec3d& world_pt);

	void IntegrateVelocity(double dt, const Vec3d& gravity, double linear_damping = 0.15, double angular_damping = 0.25);
	void IntegratePosition(double dt);
};

} // namespace dg4
