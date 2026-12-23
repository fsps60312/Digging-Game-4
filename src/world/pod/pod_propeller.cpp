#include "world/pod/pod_propeller.hpp"

#include "core/constants.hpp"

#include <algorithm>
#include <cfloat>
#include <cmath>

namespace dg4 {

namespace {

std::vector<Triangle> BuildBasicBladeTriangles(double radius, bool reversed) {
	std::vector<Vec3d> vs = {
		FromAngular(0.0, 0.0),
		FromAngular(1.0, 0.0),
		FromAngular(0.9, -7.0 * constants::kDegToRad),
		FromAngular(0.2, -40.0 * constants::kDegToRad),
	};
	for (auto& v : vs) v *= radius;
	if (reversed) {
		for (auto& v : vs) v.y = -v.y;
		std::reverse(vs.begin(), vs.end());
	}
	return {
		Triangle(vs[3], vs[2], vs[0], 0),
		Triangle(vs[0], vs[2], vs[3], 0),
		Triangle(vs[2], vs[1], vs[0], 0),
		Triangle(vs[0], vs[1], vs[2], 0),
	};
}

} // namespace

PodPropeller::PodPropeller(const Mat4d& local_mount) : mount_transform_(local_mount) {
	// Counter-rotating 2-tier 3-blade rotor matching CSRT PodPropeller::Types::Basic
	struct Spec {
		double radius;
		bool reversed;
		double height;
	};
	const Spec specs[2] = {
		{ 2.0, false, 1.0 },
		{ 2.0, true,  0.5 },
	};

	height_ = 0.0;
	max_height_ = 0.0;
	for (const Spec& sp : specs) {
		BladeSet set;
		set.radius = sp.radius;
		set.reversed = sp.reversed;
		set.height = sp.height;
		set.speed_ratio = 1.0;

		constexpr int kBladeCount = 3;
		const double turn_down = 20.0 * constants::kDegToRad;
		for (int i = 0; i < kBladeCount; ++i) {
			Blade b;
			const double cycle = (constants::kTwoPi * i) / kBladeCount;
			b.cycle_angle = sp.reversed ? -cycle : cycle;
			b.turn_down_angle = sp.reversed ? -turn_down : turn_down;
			b.local_tris = BuildBasicBladeTriangles(sp.radius, sp.reversed);
			set.blades.push_back(std::move(b));
		}
		height_ = std::max(height_, sp.height);
		max_height_ = std::max(max_height_, std::max(0.0, sp.radius - sp.height) + height_);
		bladesets_.push_back(std::move(set));
	}

	const double pole_radius = 0.05;
	const double z_min = height_ - max_height_;
	const double z_max = height_;
	pole_tris_ = MakeCubeTriangles(Vec3d(pole_radius, pole_radius, 0.5 * (z_max - z_min)), 0);
	pole_local_transform_ = Translate(Vec3d(0.0, 0.0, 0.5 * (z_max - z_min) + z_min));
}

double PodPropeller::AirFriction(double air_speed) {
	return 0.5 * air_speed * air_speed + 0.01 * std::abs(air_speed);
}

double PodPropeller::DownwardSpeed(const RigidBody& body_rb) {
	return Dot(body_rb.velocity, Vec3d(-std::sin(body_rb.theta), std::cos(body_rb.theta), 0.0));
}

double PodPropeller::GetLiftForce(const RigidBody& body_rb) const {
	return (omega_ - DownwardSpeed(body_rb) * 0.05) * (1.0 - fold_state_) * 5.0;
}

void PodPropeller::UpdateVelocity(double secs, const PodControlInput& input,
	const PodStats& stats, const RigidBody& body_rb) {
	double torque = 0.0;
	double friction_torque = 0.0;

	if (input.brake) {
		const double mag = std::min(stats.propeller_max_torque,
			(omega_ != 0.0) ? (stats.propeller_max_power / std::abs(omega_)) : DBL_MAX);
		friction_torque += (omega_ > 0.0 ? -1.0 : 1.0) * mag;
	} else if (input.thrust) {
		const double mag = std::min(stats.propeller_max_torque,
			(omega_ > 0.0) ? (stats.propeller_max_power / omega_) : DBL_MAX);
		torque += mag;
	}

	torque -= GetLiftForce(body_rb) / 5.0 * 2.0; // aerodynamic reaction torque

	friction_torque += (omega_ > 0.0 ? -1.0 : 1.0) * (stats.propeller_friction + AirFriction(omega_));
	if ((torque > 0.0) != (torque + friction_torque > 0.0)) {
		if (omega_ > 0.0) friction_torque = std::max(friction_torque, -torque - omega_ / secs);
		else friction_torque = std::min(friction_torque, -torque - omega_ / secs);
	}
	torque += friction_torque;
	omega_ += secs * torque;
}

void PodPropeller::UpdatePosition(double secs, const PodControlInput& input,
	const PodStats& stats, double corrective_alpha) {
	bool want_to_fold = false;
	if (input.thrust) {
		want_to_fold = false;
	} else if (input.brake && std::abs(omega_) <= constants::kPi / 10.0) {
		want_to_fold = true;
	} else if (!input.thrust && !input.brake) {
		want_to_fold = default_fold_state_;
	}

	fold_state_ = Clamp(fold_state_ + (want_to_fold ? 1.0 : -1.0) * secs / stats.propeller_folding_time, 0.0, 1.0);

	const double blade_omega = omega_ + std::abs(corrective_alpha) / 3.0;
	for (auto& set : bladesets_) {
		set.theta = std::fmod(set.theta + (set.reversed ? -1.0 : 1.0) * secs * set.speed_ratio * 5.0 * blade_omega,
			constants::kTwoPi);
	}
}

void PodPropeller::EmitTriangles(std::vector<Triangle>& dst, const Mat4d& body_transform,
	const PodMaterialIds& mtls) const {

	double blade_fold = 0.0;
	Mat4d prop_local;
	if (fold_state_ < 0.7) {
		const double f = fold_state_ / 0.7;
		blade_fold = f;
		prop_local = mount_transform_ * Translate(Vec3d(0.0, 0.0, std::sin(f * constants::kHalfPi) * (max_height_ - height_)));
	} else {
		const double h = (1.0 - fold_state_) / 0.3;
		blade_fold = 1.0;
		prop_local = mount_transform_ * Translate(Vec3d(0.0, 0.0, -height_ + h * max_height_));
	}

	const Mat4d prop_world = body_transform * prop_local;
	EmitTransformedTriangles(dst, pole_tris_, prop_world * pole_local_transform_, mtls.propeller_pole);

	const double fold_angle = constants::kHalfPi * blade_fold;
	const Mat4d rot_fold = Rotate(Vec3d(0.0, 1.0, 0.0), fold_angle);

	for (const auto& set : bladesets_) {
		const Mat4d set_world = prop_world * Translate(Vec3d(0.0, 0.0, set.height)) * Rotate(Vec3d(0.0, 0.0, 1.0), set.theta);
		for (const auto& blade : set.blades) {
			const Mat4d blade_world = set_world *
				Rotate(Vec3d(0.0, 0.0, 1.0), blade.cycle_angle) *
				rot_fold *
				Rotate(Vec3d(1.0, 0.0, 0.0), blade.turn_down_angle);
			EmitTransformedTriangles(dst, blade.local_tris, blade_world, mtls.propeller_blade);
		}
	}
}

} // namespace dg4
