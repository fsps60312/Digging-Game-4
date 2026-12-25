#include "render/camera_controller.hpp"

#include "core/constants.hpp"

#include <algorithm>
#include <cmath>

namespace dg4 {

CameraController::CameraController() {
	camera_.position = Vec3d(0.0, 0.0, 30.0);
	camera_.direction = Vec3d(0.0, 0.0, -1.0);
	camera_.up = Vec3d(0.0, 1.0, 0.0);
	camera_.fov = 60.0 * constants::kDegToRad;
}

void CameraController::UpdateFollow(const Vec3d& pod_pos, const Vec3d& pod_vel, double dt) {
	if (dt <= 0.0) return;

	// Matches CSRT PodBody::AdvanceCamera smooth follow + velocity lead + dynamic zoom
	constexpr double kLookOffset = 1.3;
	Vec3d base_pos = camera_.position - manual_offset_;
	Vec3d diff = pod_pos - base_pos;
	diff.z = 0.0;
	const double target_z = 30.0 / std::sqrt(0.4 + Length(diff) * 0.1);
	SmoothTo(base_pos, pod_pos + Vec3d(0.0, 0.0, target_z), dt, 0.2);

	camera_.position = base_pos + manual_offset_;

	Vec3d target = pod_pos + pod_vel * 0.1 - camera_.position;
	if (std::abs(target.z) > 1e-6) {
		target /= std::abs(target.z);
		const double len = std::sqrt(target.x * target.x + target.y * target.y);
		const double clamped = std::min(len, kLookOffset);
		if (clamped == 0.0) {
			target.x = target.y = 0.0;
		} else {
			target.x *= clamped / len;
			target.y *= clamped / len;
		}
		SmoothTo(camera_.direction, target, dt, 0.2);
	}
}

void CameraController::ApplyManualInput(const InputState& input, double dt) {
	if (dt <= 0.0) return;
	constexpr double kMoveSpeed = 12.0;
	const Vec3d forward = SafeNormalize(camera_.direction, Vec3d(0.0, 0.0, -1.0));
	const Vec3d right = SafeNormalize(Cross(forward, camera_.up), Vec3d(1.0, 0.0, 0.0));
	const Vec3d up = SafeNormalize(Cross(right, forward), Vec3d(0.0, 1.0, 0.0));

	if (input.IsDown(Key::T)) manual_offset_ += forward * (kMoveSpeed * dt);
	if (input.IsDown(Key::G)) manual_offset_ -= forward * (kMoveSpeed * dt);
	if (input.IsDown(Key::H)) manual_offset_ += right * (kMoveSpeed * dt);
	if (input.IsDown(Key::F)) manual_offset_ -= right * (kMoveSpeed * dt);
	if (input.IsDown(Key::Y)) manual_offset_ += up * (kMoveSpeed * dt);
	if (input.IsDown(Key::R)) manual_offset_ -= up * (kMoveSpeed * dt);

	if (input.IsDown(Key::Z)) {
		camera_.fov = Clamp(camera_.fov - 0.5 * dt, 30.0 * constants::kDegToRad, 110.0 * constants::kDegToRad);
	}
	if (input.IsDown(Key::X)) {
		camera_.fov = Clamp(camera_.fov + 0.5 * dt, 30.0 * constants::kDegToRad, 110.0 * constants::kDegToRad);
	}
	if (input.WasPressed(Key::F1)) {
		manual_offset_ = Vec3d(0.0);
		camera_.fov = 60.0 * constants::kDegToRad;
	}
}

} // namespace dg4
