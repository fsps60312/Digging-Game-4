#pragma once

#include "core/math.hpp"
#include "platform/input.hpp"
#include "render/render_scene.hpp"

namespace dg4 {

class CameraController {
public:
	CameraController();

	void UpdateFollow(const Vec3d& pod_pos, const Vec3d& pod_vel, double dt);
	void ApplyManualInput(const InputState& input, double dt);

	const CameraState& State() const { return camera_; }
	CameraState& State() { return camera_; }

private:
	CameraState camera_;
	Vec3d manual_offset_{ 0.0, 0.0, 0.0 };
};

} // namespace dg4
