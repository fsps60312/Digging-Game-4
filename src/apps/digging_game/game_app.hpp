#pragma once

#include "render/camera_controller.hpp"
#include "platform/window.hpp"
#include "render/raytracer_renderer.hpp"
#include "render/render_scene.hpp"
#include "world/world.hpp"

#include <string>

namespace dg4 {

struct AppConfig {
	int width = constants::kDefaultScreenWidth;
	int height = constants::kDefaultScreenHeight;
	bool vsync = true;
	bool enable_sbvh = true;
	std::string asset_dir = "assets";
	std::string shader_dir = "shaders";
};

class GameApp {
public:
	int Run(const AppConfig& config);

private:
	static PodControlInput MapPodControls(const InputState& input);

	PlatformWindow window_;
	RenderScene scene_;
	RaytracerRenderer renderer_;
	World world_;
	CameraController camera_;
};

} // namespace dg4
