#include "game/game_app.hpp"

#include "render/gl_loader.hpp"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <iostream>

namespace dg4 {

PodControlInput GameApp::MapPodControls(const InputState& input) {
	PodControlInput ctrl;
	ctrl.thrust = input.IsDown(Key::W) || input.IsDown(Key::Up);
	ctrl.brake  = input.IsDown(Key::S) || input.IsDown(Key::Down);
	ctrl.left   = input.IsDown(Key::A) || input.IsDown(Key::Left);
	ctrl.right  = input.IsDown(Key::D) || input.IsDown(Key::Right);
	return ctrl;
}

int GameApp::Run(const AppConfig& config) {
	WindowConfig win_cfg;
	win_cfg.title = "Digging Game 4 — Compute Shader Ray Tracing";
	win_cfg.width = config.width;
	win_cfg.height = config.height;
	win_cfg.resizable = true;
	win_cfg.vsync = config.vsync;

	std::string err;
	if (!window_.Create(win_cfg, &err)) {
		std::cerr << "[GameApp] Window init failed: " << err << "\n";
		return 1;
	}
	if (!gl::LoadGL43(&err)) {
		std::cerr << "[GameApp] OpenGL 4.3 loader failed: " << err << "\n";
		return 1;
	}
#ifndef NDEBUG
	gl::EnableDebugLogging();
#endif
	gl::PrintDeviceInfo();

	if (!renderer_.Init(window_.Width(), window_.Height(), config.shader_dir, &err)) {
		std::cerr << "[GameApp] Renderer init failed: " << err << "\n";
		return 1;
	}
	renderer_.Bvh().enable_sbvh = config.enable_sbvh;

	world_.InitRenderResources(scene_, config.asset_dir);

	using Clock = std::chrono::steady_clock;
	auto last_time = Clock::now();
	auto last_report = last_time;
	int frame_count = 0;

	while (!window_.ShouldClose()) {
		window_.PollEvents();
		if (window_.Input().IsDown(Key::Escape)) {
			window_.RequestClose();
			break;
		}
		if (window_.ConsumeResized()) {
			renderer_.Resize(window_.Width(), window_.Height());
		}

		const auto now = Clock::now();
		const double dt = std::chrono::duration<double>(now - last_time).count();
		last_time = now;

		const PodControlInput pod_ctrl = MapPodControls(window_.Input());
		camera_.ApplyManualInput(window_.Input(), dt);

		const XYBounds visible = WorldGrid::ComputeVisibleXYBounds(
			camera_.State(), window_.Width(), window_.Height());
		const StepStats step_stats = world_.Advance(dt, pod_ctrl, visible);

		camera_.UpdateFollow(world_.PlayerPod().Body().position,
			world_.PlayerPod().Body().velocity, std::min(dt, 0.05));

		world_.ExtractRenderScene(scene_, camera_.State(), window_.Width(), window_.Height());
		const RenderStats rstats = renderer_.Render(scene_, world_.Random().NextU32());
		window_.SwapBuffers();

		++frame_count;
		const double report_dt = std::chrono::duration<double>(now - last_report).count();
		if (report_dt >= 1.0) {
			const double ms = (report_dt * 1000.0) / frame_count;
			char title_buf[192];
			std::snprintf(title_buf, sizeof(title_buf),
				"Digging Game 4 | %.2f ms (%.1f FPS) | %d tris | %d BVH4 | %d substeps",
				ms, frame_count / report_dt, rstats.triangle_count, rstats.bvh4_node_count, step_stats.substeps);
			window_.SetTitle(title_buf);
			std::printf("%s\n", title_buf);
			frame_count = 0;
			last_report = now;
		}
	}

	renderer_.Shutdown();
	window_.Destroy();
	return 0;
}

} // namespace dg4
