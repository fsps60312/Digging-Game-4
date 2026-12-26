#include "core/log.hpp"
#include "core/paths.hpp"
#include "core/version.hpp"
#include "apps/physics_visualizer/scenarios/scenario.hpp"
#include "apps/physics_visualizer/visualizer_app.hpp"
#include "apps/physics_visualizer/visualizer_cli.hpp"

#include <algorithm>
#include <cstdlib>
#include <exception>
#include <iostream>
#include <string>
#include <vector>

int main(int argc, char** argv) {
	using namespace dg4;
	using namespace dg4::vis;

	VisualizerConfig cfg;
	std::string cli_scenario;
	std::string cli_category;
	bool headless = false;
	bool list_only = false;
	bool record_mp4 = false;
	bool has_size_override = false;
	PhysicsVideoOptions vid_opts;
	std::string cli_assets, cli_shaders, cli_log;

	for (int i = 1; i < argc; ++i) {
		const std::string arg = argv[i];
		if (arg == "--width" && i + 1 < argc) { cfg.width = std::atoi(argv[++i]); has_size_override = true; }
		else if (arg == "--height" && i + 1 < argc) { cfg.height = std::atoi(argv[++i]); has_size_override = true; }
		else if (arg == "--record-mp4" && i + 1 < argc) { record_mp4 = true; vid_opts.output_path = argv[++i]; }
		else if (arg == "--frames-dir" && i + 1 < argc) { record_mp4 = true; vid_opts.frames_dir = argv[++i]; }
		else if (arg == "--duration" && i + 1 < argc) vid_opts.duration_sec = std::atof(argv[++i]);
		else if (arg == "--fps" && i + 1 < argc) vid_opts.fps = std::atoi(argv[++i]);
		else if (arg == "--crf" && i + 1 < argc) vid_opts.crf = std::atoi(argv[++i]);
		else if (arg == "--caption" && i + 1 < argc) vid_opts.caption = argv[++i];
		else if (arg == "--scenario" && i + 1 < argc) cli_scenario = argv[++i];
		else if (arg == "--category" && i + 1 < argc) cli_category = argv[++i];
		else if (arg == "--list") list_only = true;
		else if (arg == "--vsync") cfg.vsync = true;
		else if (arg == "--no-vsync") cfg.vsync = false;
		else if (arg == "--no-sbvh") cfg.enable_sbvh = false;
		else if (arg == "--headless" || arg == "--run-all") headless = true;
		else if (arg == "--slow") cfg.init_time_scale = 0.25;
		else if (arg == "--no-overlay") cfg.debug_overlay = false;
		else if (arg == "--debug-overlay") cfg.debug_overlay = true;
		else if (arg == "--assets" && i + 1 < argc) cli_assets = argv[++i];
		else if (arg == "--shaders" && i + 1 < argc) cli_shaders = argv[++i];
		else if (arg == "--log" && i + 1 < argc) cli_log = argv[++i];
		else if (arg == "--version" || arg == "-v") {
			std::cout << "Digging Game 4 Physics Visualizer v" << EngineVersionString() << "\n";
			return 0;
		}
		else if (arg == "--help" || arg == "-h") {
			PrintControlsLegend(FilterScenariosByCategory(""));
			std::cout << "CLI Options:\n"
			          << "  --version, -v         Print engine version (SemVer 2.0.0) and exit\n"
			          << "  --list                List all scenarios with IDs, slugs, and categories\n"
			          << "  --scenario <id|slug>  Start at (or run headless) scenario by ID or slug\n"
			          << "  --category <name>     Filter scenarios by category (e.g. Digging, Flight)\n"
			          << "  --headless            Run matching scenarios headlessly without GUI and exit\n"
			          << "  --record-mp4 <file>   Record active scenario to MP4 headlessly (ffmpeg)\n"
			          << "  --frames-dir <dir>    Write PNG frame sequence instead of MP4\n"
			          << "  --duration S --fps N --crf N --caption <text>\n"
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
			cfg.start_pos = static_cast<size_t>(std::distance(active_indices.begin(), it));
		}
	}

	if (list_only) {
		PrintScenarioList(active_indices);
		return 0;
	}

	const ResolvedPaths paths = ResolveProjectPaths(
		argc > 0 ? argv[0] : "", cli_assets, cli_shaders,
		cli_log.empty() ? std::string() : cli_log);

	if (record_mp4) {
		size_t target_idx = active_indices[cfg.start_pos];
		if (!cli_scenario.empty()) {
			const auto found = FindScenarioIndex(cli_scenario);
			if (found.has_value()) target_idx = *found;
		}
		vid_opts.width = has_size_override ? cfg.width : 640;
		vid_opts.height = has_size_override ? cfg.height : 360;
		vid_opts.time_scale = cfg.init_time_scale;
		vid_opts.debug_overlay = cfg.debug_overlay;
		vid_opts.enable_sbvh = cfg.enable_sbvh;
		return RunRecordScenarioToMp4(paths.assets_dir, target_idx, vid_opts);
	}
	if (headless) {
		return RunHeadlessSuite(paths.assets_dir, active_indices);
	}

	const std::string log_path = cli_log.empty() ? (paths.root_dir + "/physics_visualizer.log") : cli_log;
	log::Init(log_path, LogLevel::Debug);
	log::InstallCrashHandlers();

	DG4_LOG_INFO("BOOT", "=== Digging Game 4 Physics Visualizer v", EngineVersionString(), " starting ===");
	DG4_LOG_INFO("BOOT", "Assets='", paths.assets_dir, "' | Shaders='", paths.shaders_dir,
		"' | Scenarios=", active_indices.size());
	PrintControlsLegend(active_indices);

	cfg.assets_dir = paths.assets_dir;
	cfg.shaders_dir = paths.shaders_dir;

	int exit_code = 0;
	try {
		exit_code = RunPhysicsVisualizerGui(cfg, active_indices);
	} catch (const std::exception& e) {
		DG4_LOG_FATAL("CRASH", "Unhandled exception in physics_visualizer: ", e.what());
		exit_code = 1;
	}

	log::Shutdown();
	return exit_code;
}
