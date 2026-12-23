#include "core/constants.hpp"
#include "core/log.hpp"
#include "core/math.hpp"
#include "core/paths.hpp"
#include "game/camera_controller.hpp"
#include "platform/window.hpp"
#include "render/gl_loader.hpp"
#include "render/raytracer_renderer.hpp"
#include "render/render_scene.hpp"
#include "scenarios/debug_overlay.hpp"
#include "scenarios/scenario.hpp"
#include "world/world.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <exception>
#include <iostream>
#include <string>
#include <vector>

namespace {

using namespace dg4;

PodControlInput MapManualControls(const InputState& input) {
	PodControlInput c;
	c.thrust = input.IsDown(Key::W) || input.IsDown(Key::Up);
	c.brake  = input.IsDown(Key::S) || input.IsDown(Key::Down);
	c.left   = input.IsDown(Key::A) || input.IsDown(Key::Left);
	c.right  = input.IsDown(Key::D) || input.IsDown(Key::Right);
	return c;
}

void PrintScenarioList(const std::vector<size_t>& active_indices, size_t current_pos = SIZE_MAX) {
	const auto& all = GetAllPhysicsScenarios();
	std::cout << "\nScenarios (" << active_indices.size() << " total):\n";
	for (size_t pos = 0; pos < active_indices.size(); ++pos) {
		const auto& sc = all[active_indices[pos]];
		const char* marker = (pos == current_pos) ? "->" : "  ";
		std::printf(" %s [%2d] (%-10s) %-26s [%-16s] %s\n",
			marker, sc.id, sc.category.c_str(), sc.name.c_str(), sc.slug.c_str(), sc.description.c_str());
	}
	std::cout << "\n";
}

void PrintControlsLegend(const std::vector<size_t>& active_indices) {
	std::cout << "\n=== Digging Game 4 — 3D Physics Simulation Visualizer ===\n";
	PrintScenarioList(active_indices);
	std::cout << "Controls:\n"
	          << "  [ / ] or P / N   Previous / Next scenario (scales to any scenario count)\n"
	          << "  PageUp / PageDn  Previous / Next page of 10 scenarios (or Tab for next page)\n"
	          << "  1..9, 0          Quick-jump to slot 1..10 on current page\n"
	          << "  L                Print full scenario list to console\n"
	          << "  ? (or /)         Toggle on-screen help overlay (+ print controls to console)\n"
	          << "  Space            Pause / Resume\n"
	          << "  E / Q            Single-step 1/60s (E) or micro-step 1/240s (Q) while paused\n"
	          << "  F2 / F3 / F4     Time scale slower / faster (0.1x..2.0x) / reset 1.0x\n"
	          << "  F5               Reset current scenario\n"
	          << "  F6               Toggle genuine 3D physics debug overlay (vel/force/springs/contacts)\n"
	          << "  F7               Toggle Manual Pilot (W/A/S/D) vs Scripted Scenario\n"
	          << "  F8               Toggle 3D Orbit Camera vs Smooth Follow Camera\n"
	          << "  T/G/F/H/R/Y      Camera move (Follow) or Zoom/Yaw/Pitch (Orbit)\n"
	          << "  Z / X            Adjust FoV | F1 Reset Camera | Esc Close Help / Quit\n\n";
}

std::string BuildVisualizerHelpOverlay(const std::vector<size_t>& active_indices, size_t active_pos, size_t page_size) {
	const auto& all = GetAllPhysicsScenarios();
	const auto& sc = all[active_indices[active_pos]];
	const size_t total = active_indices.size();
	const size_t page = active_pos / page_size + 1;
	const size_t total_pages = (total + page_size - 1) / page_size;

	std::string s;
	s += "# PHYSICS VISUALIZER HELP  (#" + std::to_string(sc.id) + "/" + std::to_string(total) + " " + sc.name + ")\n";
	s += "[ / ] or P / N     Previous / Next scenario (wraps 1.." + std::to_string(total) + ")\n";
	s += "PgUp / PgDn / Tab  Previous / Next page (Page " + std::to_string(page) + "/" + std::to_string(total_pages) + ")\n";
	s += "1..9, 0            Quick-jump to slot 1..10 on current page\n";
	s += "L                  Print full scenario catalog to console\n";
	s += "---\n";
	s += "Space              Pause / Resume simulation\n";
	s += "E / Q              Single-step 1/60s (E) or 1/240s (Q) paused\n";
	s += "F2 / F3 / F4       Time scale slower / faster / reset 1.0x\n";
	s += "F5                 Reset active scenario\n";
	s += "---\n";
	s += "F6                 Toggle 3D physics debug overlay\n";
	s += "F7                 Toggle Manual (W/A/S/D) vs Scripted pilot\n";
	s += "F8                 Toggle 3D Orbit vs Smooth Follow camera\n";
	s += "T/G F/H R/Y Z/X    Camera zoom / orbit-pan / pitch / FoV\n";
	s += "F1                 Reset camera view\n";
	s += "---\n";
	s += "? (or /)           Toggle this help overlay\n";
	s += "Esc                Close help / Quit visualizer\n";
	s += "* Category: " + sc.category + " | Press ? or Esc to close";
	return s;
}

int RunHeadlessSuite(const std::string& asset_dir, const std::vector<size_t>& indices) {
	RenderScene scene;
	int failures = 0;

	std::cout << "=== Digging Game 4 — Headless Physics Scenario Suite (" << indices.size() << " scenario(s)) ===\n";
	for (size_t idx : indices) {
		std::string report;
		const bool ok = RunScenarioHeadless(idx, scene, asset_dir, report);
		std::cout << "  " << report << "\n";
		if (!ok) ++failures;
	}
	if (failures == 0) {
		std::cout << "ALL SCENARIOS PASSED!\n";
		return 0;
	}
	std::cerr << failures << " SCENARIO(S) FAILED!\n";
	return 1;
}

} // namespace

int main(int argc, char** argv) {
	int width = constants::kDefaultScreenWidth;
	int height = constants::kDefaultScreenHeight;
	std::string cli_scenario;
	std::string cli_category;
	bool vsync = true;
	bool enable_sbvh = true;
	bool headless = false;
	bool list_only = false;
	bool debug_overlay = true;
	double init_time_scale = 1.0;
	std::string cli_assets, cli_shaders, cli_log;

	for (int i = 1; i < argc; ++i) {
		const std::string arg = argv[i];
		if (arg == "--width" && i + 1 < argc) width = std::atoi(argv[++i]);
		else if (arg == "--height" && i + 1 < argc) height = std::atoi(argv[++i]);
		else if (arg == "--scenario" && i + 1 < argc) cli_scenario = argv[++i];
		else if (arg == "--category" && i + 1 < argc) cli_category = argv[++i];
		else if (arg == "--list") list_only = true;
		else if (arg == "--vsync") vsync = true;
		else if (arg == "--no-vsync") vsync = false;
		else if (arg == "--no-sbvh") enable_sbvh = false;
		else if (arg == "--headless" || arg == "--run-all") headless = true;
		else if (arg == "--slow") init_time_scale = 0.25;
		else if (arg == "--no-overlay") debug_overlay = false;
		else if (arg == "--debug-overlay") debug_overlay = true;
		else if (arg == "--assets" && i + 1 < argc) cli_assets = argv[++i];
		else if (arg == "--shaders" && i + 1 < argc) cli_shaders = argv[++i];
		else if (arg == "--log" && i + 1 < argc) cli_log = argv[++i];
		else if (arg == "--help" || arg == "-h") {
			PrintControlsLegend(FilterScenariosByCategory(""));
			std::cout << "CLI Options:\n"
			          << "  --list                List all scenarios with IDs, slugs, and categories\n"
			          << "  --scenario <id|slug>  Start at (or run headless) scenario by ID or slug\n"
			          << "  --category <name>     Filter scenarios by category (e.g. Digging, Flight)\n"
			          << "  --headless            Run matching scenarios headlessly without GUI and exit\n"
			          << "  --slow                Start at 0.25x slow motion\n"
			          << "  --no-overlay          Start with 3D debug overlay hidden\n"
			          << "  --width N --height N --no-vsync --no-sbvh\n";
			return 0;
		}
	}

	std::vector<size_t> active_indices = FilterScenariosByCategory(cli_category);
	if (active_indices.empty()) {
		std::cerr << "No scenarios matched category '" << cli_category << "'. Use --list to see available categories.\n";
		return 1;
	}

	size_t start_pos = 0;
	if (!cli_scenario.empty()) {
		const auto found = FindScenarioIndex(cli_scenario);
		if (!found.has_value()) {
			std::cerr << "Unknown scenario '" << cli_scenario << "'. Use --list to see valid IDs/slugs.\n";
			return 1;
		}
		if (headless) {
			active_indices = { *found };
		} else {
			auto it = std::find(active_indices.begin(), active_indices.end(), *found);
			if (it == active_indices.end()) {
				active_indices = FilterScenariosByCategory("");
				it = std::find(active_indices.begin(), active_indices.end(), *found);
			}
			start_pos = static_cast<size_t>(std::distance(active_indices.begin(), it));
		}
	}

	if (list_only) {
		PrintScenarioList(active_indices);
		return 0;
	}

	const ResolvedPaths paths = ResolveProjectPaths(
		argc > 0 ? argv[0] : "", cli_assets, cli_shaders,
		cli_log.empty() ? std::string() : cli_log);

	if (headless) {
		return RunHeadlessSuite(paths.assets_dir, active_indices);
	}

	const std::string log_path = cli_log.empty() ? (paths.root_dir + "/physics_visualizer.log") : cli_log;
	log::Init(log_path, LogLevel::Debug);
	log::InstallCrashHandlers();

	DG4_LOG_INFO("BOOT", "=== Digging Game 4 Physics Visualizer starting ===");
	DG4_LOG_INFO("BOOT", "Assets='", paths.assets_dir, "' | Shaders='", paths.shaders_dir,
		"' | Scenarios=", active_indices.size());
	PrintControlsLegend(active_indices);

	int exit_code = 0;
	try {
		PlatformWindow window;
		WindowConfig wcfg;
		wcfg.title = "Digging Game 4 — Physics Visualizer";
		wcfg.width = width;
		wcfg.height = height;
		wcfg.resizable = true;
		wcfg.vsync = vsync;

		std::string err;
		if (!window.Create(wcfg, &err)) {
			DG4_LOG_FATAL("VIS", "Window init failed: ", err);
			log::Shutdown();
			return 1;
		}
		if (!gl::LoadGL43(&err)) {
			DG4_LOG_FATAL("VIS", "OpenGL 4.3 loader failed: ", err);
			log::Shutdown();
			return 1;
		}
		gl::EnableDebugLogging();
		gl::PrintDeviceInfo();

		RaytracerRenderer renderer;
		if (!renderer.Init(window.Width(), window.Height(), paths.shaders_dir, &err)) {
			DG4_LOG_FATAL("VIS", "Renderer init failed: ", err);
			log::Shutdown();
			return 1;
		}
		renderer.Bvh().enable_sbvh = enable_sbvh;

		RenderScene scene;
		World world;
		world.InitRenderResources(scene, paths.assets_dir);

		PhysicsDebugOverlay overlay;
		overlay.RegisterMaterials(scene);

		ScenarioRunner runner;
		CameraController follow_cam;

		const double kTimeScales[] = { 0.1, 0.25, 0.5, 1.0, 2.0 };
		int scale_idx = 3;
		if (init_time_scale <= 0.3) scale_idx = 1;

		bool paused = false;
		bool manual_mode = false;
		bool orbit_mode = false;
		double orbit_yaw = 0.0;
		double orbit_pitch = 0.12;
		double orbit_dist = 32.0;

		bool evaluated = false;
		bool eval_passed = false;
		std::string eval_summary;
		bool show_help = false;

		size_t active_pos = start_pos;
		constexpr size_t kPageSize = 10;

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

			// Arbitrary-count scenario navigation: [ / P (prev), ] / N (next), PageUp/PageDown/Tab (pages of 10)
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
					const size_t next_page = (cur_page + 1) % total_pages;
					load_pos(next_page * kPageSize);
				}
				if (in.WasPressed(Key::PageUp)) {
					const size_t prev_page = (cur_page + total_pages - 1) % total_pages;
					load_pos(prev_page * kPageSize);
				}
			}

			// Quick-jump 1..9, 0 within the current page of 10 scenarios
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

			if (in.WasPressed(Key::L)) {
				PrintScenarioList(active_indices, active_pos);
			}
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
			if (in.WasPressed(Key::F5)) {
				load_pos(active_pos);
			}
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
				char title[256];
				std::snprintf(title, sizeof(title),
					"[#%d/%zu %s: %s] %s | t=%.2fs/%.1fs | %.2fx %s | %.1f FPS | %d tris | %d sub | %s %s | ?=Help",
					sc.id, total, sc.category.c_str(), sc.name.c_str(), status_str,
					runner.Metrics().elapsed, sc.default_duration,
					kTimeScales[scale_idx], paused ? "PAUSED" : "",
					frame_count / report_dt, rstats.triangle_count, step_stats.substeps,
					debug_overlay ? "DBG:ON" : "DBG:OFF",
					orbit_mode ? "ORBIT" : "FOLLOW");
				window.SetTitle(title);
				frame_count = 0;
				last_report = now;
			}
		}

		renderer.Shutdown();
		window.Destroy();
	} catch (const std::exception& e) {
		DG4_LOG_FATAL("VIS", "Uncaught std::exception: ", e.what());
		exit_code = 1;
	}

	DG4_LOG_INFO("BOOT", "=== Physics Visualizer exiting (code=", exit_code, ") ===");
	log::Shutdown();
	return exit_code;
}
