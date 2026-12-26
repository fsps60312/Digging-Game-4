#include "apps/physics_visualizer/visualizer_app.hpp"

#include "core/log.hpp"
#include "core/version.hpp"
#include "render/camera_controller.hpp"
#include "platform/window.hpp"
#include "render/gl_loader.hpp"
#include "render/raytracer_renderer.hpp"
#include "apps/physics_visualizer/scenarios/debug_overlay.hpp"
#include "apps/physics_visualizer/scenarios/scenario.hpp"
#include "apps/physics_visualizer/visualizer_cli.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>

namespace dg4 {
namespace vis {

namespace {

PodControlInput MapManualControls(const InputState& input) {
	PodControlInput c;
	c.thrust = input.IsDown(Key::W) || input.IsDown(Key::Up);
	c.brake  = input.IsDown(Key::S) || input.IsDown(Key::Down);
	c.left   = input.IsDown(Key::A) || input.IsDown(Key::Left);
	c.right  = input.IsDown(Key::D) || input.IsDown(Key::Right);
	return c;
}

} // namespace

int RunPhysicsVisualizerGui(const VisualizerConfig& cfg, const std::vector<size_t>& active_indices) {
	PlatformWindow window;
	WindowConfig wcfg;
	wcfg.title = std::string("Digging Game 4 v") + std::string(EngineVersionString()) + " — Physics Visualizer";
	wcfg.width = cfg.width;
	wcfg.height = cfg.height;
	wcfg.resizable = true;
	wcfg.vsync = cfg.vsync;

	std::string err;
	if (!window.Create(wcfg, &err)) {
		DG4_LOG_FATAL("VIS", "Window init failed: ", err);
		return 1;
	}
	if (!gl::LoadGL43(&err)) {
		DG4_LOG_FATAL("VIS", "OpenGL 4.3 loader failed: ", err);
		return 1;
	}
	gl::EnableDebugLogging();
	gl::PrintDeviceInfo();

	RaytracerRenderer renderer;
	if (!renderer.Init(window.Width(), window.Height(), cfg.shaders_dir, &err)) {
		DG4_LOG_FATAL("VIS", "Renderer init failed: ", err);
		return 1;
	}
	renderer.Bvh().enable_sbvh = cfg.enable_sbvh;

	RenderScene scene;
	World world;
	world.InitRenderResources(scene, cfg.assets_dir);
	PhysicsDebugOverlay overlay;
	overlay.RegisterMaterials(scene);

	ScenarioRunner runner;
	CameraController follow_cam;

	const double kTimeScales[] = { 0.1, 0.25, 0.5, 1.0, 2.0 };
	int scale_idx = (cfg.init_time_scale <= 0.3) ? 1 : 3;

	bool paused = false;
	bool manual_mode = false;
	bool orbit_mode = false;
	bool debug_overlay = cfg.debug_overlay;
	double orbit_yaw = 0.0;
	double orbit_pitch = 0.12;
	double orbit_dist = 32.0;

	bool evaluated = false;
	bool eval_passed = false;
	std::string eval_summary;
	bool show_help = false;

	size_t active_pos = cfg.start_pos;

	auto load_pos = [&](size_t pos) {
		active_pos = pos % active_indices.size();
		runner.LoadScenario(active_indices[active_pos], world);
		evaluated = false;
		eval_passed = false;
		eval_summary.clear();
		follow_cam = CameraController{};
		follow_cam.State().position = world.PlayerPod().Body().position + Vec3d(0.0, 0.0, 32.0);
		orbit_yaw = 0.0;
		orbit_pitch = 0.12;
		orbit_dist = 32.0;
		if (show_help) {
			renderer.SetOverlayText(BuildVisualizerHelpOverlay(active_indices, active_pos, kPageSize));
		}
		const auto& sc = runner.ActiveScenario();
		DG4_LOG_INFO("SCENARIO", "Loaded #", sc.id, "/", active_indices.size(),
			" [", sc.category, "] '", sc.name, "' (", sc.slug, "): ", sc.description);
	};

	load_pos(active_pos);

	using Clock = std::chrono::steady_clock;
	auto last_time = Clock::now();
	auto last_report = last_time;
	int frame_count = 0;

	while (!window.ShouldClose()) {
		window.PollEvents();
		const InputState& in = window.Input();

		if (in.WasPressed(Key::Escape)) {
			if (show_help) {
				show_help = false;
				renderer.SetOverlayText("");
			} else {
				window.RequestClose();
				break;
			}
		}
		if (window.ConsumeResized()) {
			renderer.Resize(window.Width(), window.Height());
		}

		const size_t total = active_indices.size();
		if (in.WasPressed(Key::LeftBracket) || in.WasPressed(Key::P)) {
			load_pos((active_pos + total - 1) % total);
		}
		if (in.WasPressed(Key::RightBracket) || in.WasPressed(Key::N)) {
			load_pos((active_pos + 1) % total);
		}
		const size_t total_pages = (total + kPageSize - 1) / kPageSize;
		if (total_pages > 1) {
			const size_t cur_page = active_pos / kPageSize;
			if (in.WasPressed(Key::PageDown) || in.WasPressed(Key::Tab)) {
				load_pos(((cur_page + 1) % total_pages) * kPageSize);
			}
			if (in.WasPressed(Key::PageUp)) {
				load_pos(((cur_page + total_pages - 1) % total_pages) * kPageSize);
			}
		}

		const Key digit_keys[10] = {
			Key::Digit1, Key::Digit2, Key::Digit3, Key::Digit4, Key::Digit5,
			Key::Digit6, Key::Digit7, Key::Digit8, Key::Digit9, Key::Digit0
		};
		const size_t page_base = (active_pos / kPageSize) * kPageSize;
		for (size_t slot = 0; slot < 10; ++slot) {
			if (in.WasPressed(digit_keys[slot])) {
				const size_t target = page_base + slot;
				if (target < total) load_pos(target);
			}
		}

		if (in.WasPressed(Key::L)) PrintScenarioList(active_indices, active_pos);
		if (in.WasPressed(Key::Slash)) {
			show_help = !show_help;
			renderer.SetOverlayText(show_help ? BuildVisualizerHelpOverlay(active_indices, active_pos, kPageSize) : "");
			if (show_help) {
				PrintControlsLegend(active_indices);
				DG4_LOG_INFO("VIS", "Help overlay opened (? pressed)");
			}
		}
		if (in.WasPressed(Key::Space)) {
			paused = !paused;
			DG4_LOG_INFO("VIS", paused ? "Paused" : "Resumed");
		}
		if (in.WasPressed(Key::F2)) {
			scale_idx = std::max(0, scale_idx - 1);
			DG4_LOG_INFO("VIS", "Time scale = ", kTimeScales[scale_idx], "x");
		}
		if (in.WasPressed(Key::F3)) {
			scale_idx = std::min(4, scale_idx + 1);
			DG4_LOG_INFO("VIS", "Time scale = ", kTimeScales[scale_idx], "x");
		}
		if (in.WasPressed(Key::F4)) {
			scale_idx = 3;
			DG4_LOG_INFO("VIS", "Time scale reset to 1.0x");
		}
		if (in.WasPressed(Key::F5)) load_pos(active_pos);
		if (in.WasPressed(Key::F6)) {
			debug_overlay = !debug_overlay;
			DG4_LOG_INFO("VIS", "3D Physics Debug Overlay = ", debug_overlay ? "ON" : "OFF");
		}
		if (in.WasPressed(Key::F7)) {
			manual_mode = !manual_mode;
			DG4_LOG_INFO("VIS", "Pilot mode = ", manual_mode ? "MANUAL (W/A/S/D)" : "SCRIPTED");
		}
		if (in.WasPressed(Key::F8)) {
			orbit_mode = !orbit_mode;
			DG4_LOG_INFO("VIS", "Camera mode = ", orbit_mode ? "3D ORBIT" : "SMOOTH FOLLOW");
		}

		const auto now = Clock::now();
		const double real_dt = std::min(std::chrono::duration<double>(now - last_time).count(), 0.05);
		last_time = now;

		double sim_dt = 0.0;
		if (!paused) {
			sim_dt = real_dt * kTimeScales[scale_idx];
		} else if (in.WasPressed(Key::E)) {
			sim_dt = 1.0 / 60.0;
		} else if (in.WasPressed(Key::Q)) {
			sim_dt = 1.0 / 240.0;
		}

		CameraState active_cam;
		if (orbit_mode) {
			if (in.IsDown(Key::F)) orbit_yaw -= 1.4 * real_dt;
			if (in.IsDown(Key::H)) orbit_yaw += 1.4 * real_dt;
			if (in.IsDown(Key::R)) orbit_pitch = Clamp(orbit_pitch + 1.2 * real_dt, -1.2, 1.2);
			if (in.IsDown(Key::Y)) orbit_pitch = Clamp(orbit_pitch - 1.2 * real_dt, -1.2, 1.2);
			if (in.IsDown(Key::T)) orbit_dist = Clamp(orbit_dist - 18.0 * real_dt, 6.0, 90.0);
			if (in.IsDown(Key::G)) orbit_dist = Clamp(orbit_dist + 18.0 * real_dt, 6.0, 90.0);
			if (in.WasPressed(Key::F1)) { orbit_yaw = 0.0; orbit_pitch = 0.12; orbit_dist = 32.0; }

			const Vec3d target = world.PlayerPod().Body().position;
			const Vec3d offset(
				orbit_dist * std::cos(orbit_pitch) * std::sin(orbit_yaw),
				orbit_dist * std::sin(orbit_pitch),
				orbit_dist * std::cos(orbit_pitch) * std::cos(orbit_yaw));
			active_cam.position = target + offset;
			active_cam.direction = SafeNormalize(target - active_cam.position, Vec3d(0.0, 0.0, -1.0));
			active_cam.up = Vec3d(0.0, 1.0, 0.0);
			active_cam.fov = follow_cam.State().fov;
		} else {
			follow_cam.ApplyManualInput(in, real_dt);
			if (sim_dt > 0.0) {
				follow_cam.UpdateFollow(world.PlayerPod().Body().position,
					world.PlayerPod().Body().velocity, std::min(real_dt, 0.05));
			}
			active_cam = follow_cam.State();
		}

		StepStats step_stats{};
		if (sim_dt > 0.0) {
			const XYBounds visible = WorldGrid::ComputeVisibleXYBounds(
				active_cam, window.Width(), window.Height());
			const XYBounds cull{
				std::min(visible.x_min, world.PlayerPod().Body().position.x - 60.0),
				std::max(visible.x_max, world.PlayerPod().Body().position.x + 60.0),
				std::min(visible.y_min, world.PlayerPod().Body().position.y - 60.0),
				std::max(visible.y_max, world.PlayerPod().Body().position.y + 60.0)
			};
			step_stats = runner.Step(sim_dt, world, cull, manual_mode, MapManualControls(in));

			if (!manual_mode && !evaluated && runner.Metrics().elapsed >= runner.ActiveScenario().default_duration) {
				eval_passed = runner.Evaluate(world, eval_summary);
				evaluated = true;
				DG4_LOG_INFO("VERIFY", "[", (eval_passed ? "PASS" : "FAIL"), "] #",
					runner.ActiveScenario().id, " ", runner.ActiveScenario().name, ": ", eval_summary);
			}
		}

		world.ExtractRenderScene(scene, active_cam, window.Width(), window.Height());
		if (debug_overlay) {
			overlay.EmitTriangles(scene.Triangles(), world);
		}
		const RenderStats rstats = renderer.Render(scene, world.Random().NextU32());
		window.SwapBuffers();

		++frame_count;
		const double report_dt = std::chrono::duration<double>(now - last_report).count();
		if (report_dt >= 0.5) {
			const auto& sc = runner.ActiveScenario();
			const char* status_str = manual_mode ? "MANUAL"
				: (evaluated ? (eval_passed ? "PASS" : "FAIL") : "RUN");
			char title[288];
			std::snprintf(title, sizeof(title),
				"DG4 v%s [#%d/%zu %s: %s] %s | t=%.2fs/%.1fs | %.2fx %s | %.1f FPS | %dx%d | %d tris | %d sub | %s %s | ?=Help",
				EngineVersionString().data(),
				sc.id, total, sc.category.c_str(), sc.name.c_str(), status_str,
				runner.Metrics().elapsed, sc.default_duration,
				kTimeScales[scale_idx], paused ? "PAUSED" : "",
				frame_count / report_dt, window.Width(), window.Height(),
				rstats.triangle_count, step_stats.substeps,
				debug_overlay ? "DBG:ON" : "DBG:OFF",
				orbit_mode ? "ORBIT" : "FOLLOW");
			window.SetTitle(title);
			frame_count = 0;
			last_report = now;
		}
	}

	renderer.Shutdown();
	window.Destroy();
	return 0;
}

} // namespace vis
} // namespace dg4
