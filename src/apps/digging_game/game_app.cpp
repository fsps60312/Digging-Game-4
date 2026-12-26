#include "apps/digging_game/game_app.hpp"

#include "core/log.hpp"
#include "core/version.hpp"
#include "render/gl_loader.hpp"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <random>
#include <thread>

namespace dg4 {

namespace {

std::string BuildGameHelpOverlay() {
	return
		std::string("# DIGGING GAME 4 v") + std::string(EngineVersionString()) + " - CONTROLS\n"
		"W / Up Arrow       Propeller thrust (fly upward)\n"
		"S / Down Arrow     Brake / Dig downward\n"
		"A / Left Arrow     Drive / Dig left\n"
		"D / Right Arrow    Drive / Dig right\n"
		"---\n"
		"T / G              Camera zoom in / out\n"
		"F / H              Camera pan left / right\n"
		"R / Y              Camera pan up / down\n"
		"Z / X              Decrease / increase FoV\n"
		"F1                 Reset camera to default\n"
		"---\n"
		"[ / ] / \\          Rewind / forward / pause sun cycle\n"
		"P                  Pause / resume game\n"
		"---\n"
		"? (or /)           Toggle this help overlay\n"
		"Esc                Close help / Quit game\n"
		"* Press ? or Esc to close";
}

} // namespace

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
	win_cfg.title = std::string("Digging Game 4 v") + std::string(EngineVersionString()) + " — Compute Shader Ray Tracing";
	win_cfg.width = config.width;
	win_cfg.height = config.height;
	win_cfg.resizable = true;
	win_cfg.vsync = config.vsync;

	std::string err;
	if (!window_.Create(win_cfg, &err)) {
		DG4_LOG_FATAL("APP", "Window init failed: ", err);
		return 1;
	}
	if (!gl::LoadGL43(&err)) {
		DG4_LOG_FATAL("APP", "OpenGL 4.3 loader failed: ", err);
		return 1;
	}
	gl::EnableDebugLogging();
	gl::PrintDeviceInfo();

	if (!renderer_.Init(window_.Width(), window_.Height(), config.shader_dir, &err)) {
		DG4_LOG_FATAL("APP", "Renderer init failed: ", err);
		return 1;
	}
	renderer_.Bvh().enable_sbvh = config.enable_sbvh;

	uint64_t startup_seed = config.world_seed;
	if (!config.has_explicit_seed) {
		std::random_device rd;
		const uint64_t r0 = static_cast<uint64_t>(rd());
		const uint64_t r1 = static_cast<uint64_t>(rd());
		const uint64_t t_ns = static_cast<uint64_t>(
			std::chrono::high_resolution_clock::now().time_since_epoch().count());
		startup_seed = ((r0 << 32) ^ r1) ^ (t_ns * 0x9E3779B97F4A7C15ULL);
		if (startup_seed == 0) startup_seed = sky::kDefaultTerrainSeed;
	}
	world_.ResetSimulation(startup_seed);
	DG4_LOG_INFO("WORLD", "World seed = ", world_.WorldSeed(),
		(config.has_explicit_seed ? " (explicit --seed)" : " (random startup seed)"));

	world_.InitRenderResources(scene_, config.asset_dir);

	using Clock = std::chrono::steady_clock;
	auto last_time = Clock::now();
	auto last_report = last_time;
	int frame_count = 0;
	bool first_frame_logged = false;
	bool show_help = false;
	bool game_paused = false;
	bool force_paused_render = false;

	DG4_LOG_INFO("APP", "Entering main loop (SBVH=", config.enable_sbvh, ")");

	while (!window_.ShouldClose()) {
		const auto t0 = Clock::now();
		window_.PollEvents();
		const auto t1 = Clock::now();
		if (window_.Input().WasPressed(Key::Slash)) {
			show_help = !show_help;
			renderer_.SetOverlayText(show_help ? BuildGameHelpOverlay() : (game_paused ? "# PAUSED\n* Press P to resume" : ""));
			if (game_paused) force_paused_render = true;
			if (show_help) {
				DG4_LOG_INFO("HELP", "Controls: W/A/S/D or Arrows = Fly/Drive/Dig | T/G/F/H/R/Y = Camera | Z/X = FoV | F1 = Reset Camera | [ / ] / \\ = Sun | P = Pause | ? = Help | Esc = Quit");
			}
		}
		if (window_.Input().WasPressed(Key::Escape)) {
			if (show_help) {
				show_help = false;
				renderer_.SetOverlayText(game_paused ? "# PAUSED\n* Press P to resume" : "");
				if (game_paused) force_paused_render = true;
			} else {
				DG4_LOG_INFO("APP", "Escape pressed; closing window");
				window_.RequestClose();
				break;
			}
		}
		if (window_.Input().WasPressed(Key::P)) {
			game_paused = !game_paused;
			if (game_paused) {
				DG4_LOG_INFO("APP", "Game paused");
				renderer_.SetOverlayText(show_help ? BuildGameHelpOverlay() : "# PAUSED\n* Press P to resume");
				force_paused_render = true;
			} else {
				DG4_LOG_INFO("APP", "Game resumed");
				renderer_.SetOverlayText(show_help ? BuildGameHelpOverlay() : "");
				last_time = Clock::now();
			}
		}
		if (window_.ConsumeResized()) {
			renderer_.Resize(window_.Width(), window_.Height());
			if (game_paused) force_paused_render = true;
		}
		if (game_paused) {
			if (force_paused_render) {
				renderer_.Render(scene_, world_.Random().NextU32());
				window_.SwapBuffers();
				force_paused_render = false;
			}
			std::this_thread::sleep_for(std::chrono::milliseconds(30));
			continue;
		}

		const auto now = Clock::now();
		const double dt = std::chrono::duration<double>(now - last_time).count();
		last_time = now;

		const PodControlInput pod_ctrl = MapPodControls(window_.Input());
		camera_.ApplyManualInput(window_.Input(), dt);
		if (window_.Input().WasPressed(Key::Backslash)) {
			world_.SetDayCyclePaused(!world_.IsDayCyclePaused());
		}
		if (window_.Input().IsDown(Key::LeftBracket)) {
			world_.AdvanceTimeOfDay(-3.0 * std::min(dt, 0.05));
		}
		if (window_.Input().IsDown(Key::RightBracket)) {
			world_.AdvanceTimeOfDay(3.0 * std::min(dt, 0.05));
		}

		const XYBounds visible = WorldGrid::ComputeVisibleXYBounds(
			camera_.State(), window_.Width(), window_.Height());
		const StepStats step_stats = world_.Advance(dt, pod_ctrl, visible);

		camera_.UpdateFollow(world_.PlayerPod().Body().position,
			world_.PlayerPod().Body().velocity, std::min(dt, 0.05));
		const auto t2 = Clock::now();

		world_.ExtractRenderScene(scene_, camera_.State(), window_.Width(), window_.Height());
		const auto t3 = Clock::now();

		const RenderStats rstats = renderer_.Render(scene_, world_.Random().NextU32());
		const auto t4 = Clock::now();

		window_.SwapBuffers();
		const auto t5 = Clock::now();

		const double total_ms = std::chrono::duration<double, std::milli>(t5 - t0).count();
		if (first_frame_logged && total_ms > 100.0) {
			const double poll_ms = std::chrono::duration<double, std::milli>(t1 - t0).count();
			const double phys_ms = std::chrono::duration<double, std::milli>(t2 - t1).count();
			const double ext_ms  = std::chrono::duration<double, std::milli>(t3 - t2).count();
			const double ren_ms  = std::chrono::duration<double, std::milli>(t4 - t3).count();
			const double swap_ms = std::chrono::duration<double, std::milli>(t5 - t4).count();
			DG4_LOG_WARN("STALL", "Frame took ", total_ms, " ms (poll=", poll_ms,
				" phys=", phys_ms, " extract=", ext_ms, " render=", ren_ms, " swap=", swap_ms,
				" | tris=", rstats.triangle_count, " bvh4=", rstats.bvh4_node_count,
				" substeps=", step_stats.substeps, " gravel3d=", world_.Gravels().Count(),
				" fume3d=", world_.Fumes().Count(), ")");
		}

		if (!first_frame_logged) {
			gl::CheckErrors("FirstFrame");
			DG4_LOG_INFO("APP", "First frame rendered cleanly: ", window_.Width(), "x", window_.Height(),
				" | tris=", rstats.triangle_count,
				" | bvh4=", rstats.bvh4_node_count,
				" | lights=", rstats.light_count,
				" | materials=", scene_.Materials().size(),
				" | tex_pixels=", scene_.TexturePixels().size());
			first_frame_logged = true;
		}

		++frame_count;
		const double report_dt = std::chrono::duration<double>(now - last_report).count();
		if (report_dt >= 1.0) {
			const double ms = (report_dt * 1000.0) / frame_count;
			const int tod_mins = static_cast<int>(world_.TimeOfDay() * 60.0) % (24 * 60);
			const int tod_h = tod_mins / 60;
			const int tod_m = tod_mins % 60;
			char title_buf[256];
			std::snprintf(title_buf, sizeof(title_buf),
				"Digging Game 4 v%s | %.2f ms (%.1f FPS) | %dx%d | %02d:%02d%s | %d tris | %d BVH4 | ?=Help",
				EngineVersionString().data(),
				ms, frame_count / report_dt, window_.Width(), window_.Height(), tod_h, tod_m,
				world_.IsDayCyclePaused() ? " [PAUSED]" : "",
				rstats.triangle_count, rstats.bvh4_node_count);
			window_.SetTitle(title_buf);

			const auto& pos = world_.PlayerPod().Body().position;
			const auto& vel = world_.PlayerPod().Body().velocity;
			DG4_LOG_INFO("PERF", title_buf,
				" | pod=(", pos.x, ", ", pos.y, ") vel=(", vel.x, ", ", vel.y, ")",
				" ground=", world_.PlayerPod().IsOnGround(),
				" dig=", world_.PlayerPod().IsDigging(),
				" gravel3d=", world_.Gravels().Count(),
				" fume3d=", world_.Fumes().Count());

			gl::CheckErrors("PeriodicCheck");
			frame_count = 0;
			last_report = now;
		}
	}

	DG4_LOG_INFO("APP", "Shutting down cleanly");
	renderer_.Shutdown();
	window_.Destroy();
	return 0;
}

} // namespace dg4
