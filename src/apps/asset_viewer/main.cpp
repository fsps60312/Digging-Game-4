#include "core/log.hpp"
#include "core/paths.hpp"
#include "core/version.hpp"
#include "apps/asset_viewer/asset_catalog.hpp"
#include "apps/asset_viewer/studio_scene.hpp"
#include "apps/asset_viewer/viewer_app.hpp"

#include <algorithm>
#include <cstdlib>
#include <exception>
#include <filesystem>
#include <iostream>
#include <string>
#include <vector>

int main(int argc, char** argv) {
	using namespace dg4;
	using namespace dg4::viewer;

	bool headless = false;
	bool list_only = false;
	bool show_help_cli = false;
	bool render_png = false;
	bool render_world_png = false;
	bool record_mp4 = false;
	PngExportOptions png_opts;
	WorldPngOptions world_opts;
	VideoExportOptions vid_opts;
	ViewerConfig cfg;
	cfg.width = 800;
	cfg.height = 500;
	bool has_size_override = false;
	std::string cli_assets;
	std::string cli_shaders;
	std::string cli_log;
	std::string asset_token;
	std::vector<std::string> cli_objs;

	for (int i = 1; i < argc; ++i) {
		const std::string arg = argv[i];
		if (arg == "--headless") {
			headless = true;
		} else if (arg == "--list") {
			list_only = true;
		} else if (arg == "--version" || arg == "-v") {
			std::cout << "Digging Game 4 Asset Viewer v" << EngineVersionString() << "\n";
			return 0;
		} else if (arg == "--help" || arg == "-h") {
			show_help_cli = true;
		} else if (arg == "--no-sbvh") {
			cfg.enable_sbvh = false;
		} else if (arg == "--no-vsync") {
			cfg.vsync = false;
		} else if (arg == "--width" && i + 1 < argc) {
			cfg.width = std::atoi(argv[++i]);
			has_size_override = true;
		} else if (arg == "--height" && i + 1 < argc) {
			cfg.height = std::atoi(argv[++i]);
			has_size_override = true;
		} else if (arg == "--record-mp4" && i + 1 < argc) {
			record_mp4 = true;
			vid_opts.output_path = argv[++i];
		} else if (arg == "--frames-dir" && i + 1 < argc) {
			record_mp4 = true;
			vid_opts.frames_dir = argv[++i];
		} else if (arg == "--duration" && i + 1 < argc) {
			vid_opts.duration_sec = std::atof(argv[++i]);
		} else if (arg == "--fps" && i + 1 < argc) {
			vid_opts.fps = std::atoi(argv[++i]);
		} else if (arg == "--orbit-deg" && i + 1 < argc) {
			vid_opts.orbit_deg = std::atof(argv[++i]);
		} else if (arg == "--crf" && i + 1 < argc) {
			vid_opts.crf = std::atoi(argv[++i]);
		} else if (arg == "--caption" && i + 1 < argc) {
			vid_opts.caption = argv[++i];
		} else if (arg == "--assets" && i + 1 < argc) {
			cli_assets = argv[++i];
		} else if (arg == "--shaders" && i + 1 < argc) {
			cli_shaders = argv[++i];
		} else if (arg == "--log" && i + 1 < argc) {
			cli_log = argv[++i];
		} else if (arg == "--asset" && i + 1 < argc) {
			asset_token = argv[++i];
		} else if (arg == "--obj" && i + 1 < argc) {
			cli_objs.push_back(argv[++i]);
		} else if (arg == "--render-png" && i + 1 < argc) {
			render_png = true;
			png_opts.output_path = argv[++i];
		} else if (arg == "--world-png" && i + 1 < argc) {
			render_world_png = true;
			world_opts.output_path = argv[++i];
		} else if (arg == "--tod-sheet") {
			world_opts.tod_sheet = true;
		} else if (arg == "--sun-sheet") {
			world_opts.sun_sheet = true;
		} else if (arg == "--sun-react") {
			world_opts.sun_react = true;
		} else if (arg == "--sky-event" && i + 1 < argc) {
			const std::string ev = argv[++i];
			if (ev == "rocket") world_opts.sky_event = 1;
			else if (ev == "fireworks") world_opts.sky_event = 2;
			else if (ev == "meteor") world_opts.sky_event = 3;
		} else if (arg == "--sun-expr" && i + 1 < argc) {
			world_opts.sun_expr = std::clamp(std::atoi(argv[++i]), 0, 7);
		} else if (arg == "--time" && i + 1 < argc) {
			world_opts.time_of_day = std::atof(argv[++i]);
			png_opts.has_time_override = true;
			png_opts.time_override = world_opts.time_of_day;
		} else if (arg == "--cam-x" && i + 1 < argc) {
			world_opts.cam_x = std::atof(argv[++i]);
		} else if (arg == "--cam-y" && i + 1 < argc) {
			world_opts.cam_y = std::atof(argv[++i]);
		} else if (arg == "--cam-z" && i + 1 < argc) {
			world_opts.cam_z = std::atof(argv[++i]);
		} else if (arg == "--look-y-offset" && i + 1 < argc) {
			world_opts.look_y_offset = std::atof(argv[++i]);
		} else if (arg == "--underground") {
			world_opts.underground = true;
		} else if (arg == "--views") {
			png_opts.quad_views = true;
		} else if (arg == "--ssaa") {
			png_opts.ssaa_2x = true;
			world_opts.ssaa_2x = true;
		} else if (arg == "--bg-black") {
			png_opts.sky_gradient = false;
		} else if (arg == "--no-floor") {
			png_opts.display.show_floor = false;
		} else if (arg == "--gizmo") {
			png_opts.display.show_gizmo = true;
		} else if (arg == "--no-mtl") {
			png_opts.display.use_mtl = false;
		} else if (arg == "--yaw" && i + 1 < argc) {
			png_opts.yaw_deg = std::atof(argv[++i]);
		} else if (arg == "--pitch" && i + 1 < argc) {
			png_opts.pitch_deg = std::atof(argv[++i]);
		} else if (arg == "--dist-scale" && i + 1 < argc) {
			png_opts.dist_scale = std::atof(argv[++i]);
		} else if (arg == "--fov" && i + 1 < argc) {
			png_opts.fov_deg = std::atof(argv[++i]);
			png_opts.has_fov_override = true;
			world_opts.fov_deg = png_opts.fov_deg;
		} else if (arg == "--light" && i + 1 < argc) {
			png_opts.display.light_preset = std::clamp(std::atoi(argv[++i]), 0, 2);
		} else if (arg == "--livery" && i + 1 < argc) {
			png_opts.livery_index = std::max(0, std::atoi(argv[++i]));
		} else if (arg == "--seed" && i + 1 < argc) {
			const uint64_t parsed_seed = static_cast<uint64_t>(std::strtoull(argv[++i], nullptr, 0));
			cfg.has_explicit_seed = true;
			cfg.world_seed = parsed_seed;
			png_opts.has_seed_override = true;
			png_opts.seed_override = parsed_seed;
			world_opts.has_seed_override = true;
			world_opts.seed_override = parsed_seed;
		} else if (!arg.empty() && arg[0] != '-') {
			cli_objs.push_back(arg);
		}
	}

	const ResolvedPaths paths = ResolveProjectPaths(
		(argc > 0) ? argv[0] : nullptr, cli_assets, cli_shaders, cli_log);
	std::vector<AssetEntry> entries = DiscoverAssets(paths.assets_dir, cli_objs);

	if (entries.empty()) {
		std::cerr << "No 3D assets found under '" << paths.assets_dir << "'.\n";
		return 1;
	}

	if (list_only) {
		PrintAssetList(entries);
		return 0;
	}
	if (show_help_cli) {
		PrintControlsLegend(entries);
		std::cout << "CLI Options:\n"
		          << "  --version, -v         Print engine version (SemVer 2.0.0) and exit\n"
		          << "  --list                List all discovered 3D assets (IDs, slugs, paths)\n"
		          << "  --asset <id|slug>     Start at (or verify headless) a specific asset\n"
		          << "  --obj <path.obj>      Load an arbitrary Wavefront OBJ file directly\n"
		          << "  --headless            Verify asset loading + BVH4 build without GUI\n"
		          << "  --render-png <file>   Render ray-traced PNG headlessly (no GPU/X11 needed)\n"
		          << "  --record-mp4 <file>   Record turntable / scenario MP4 headlessly (ffmpeg)\n"
		          << "  --frames-dir <dir>    Write PNG frame sequence instead of MP4\n"
		          << "  --duration S --fps N --orbit-deg D --crf N --caption <text>\n"
		          << "  --world-png <file>    Render full World vista (sky, landscape, stations, caves)\n"
		          << "  --tod-sheet           With --world-png: 2x2 Dawn/Noon/Sunset/Night sheet\n"
		          << "  --sun-sheet           With --world-png: 2x2 Cute Sun expression close-ups\n"
		          << "  --sun-react           With --world-png: trigger pod-reactive sun facing\n"
		          << "  --sky-event <kind>    With --world-png: rocket | fireworks | meteor\n"
		          << "  --sun-expr <0..7>     With --world-png: force Cute Sun expression preset\n"
		          << "  --time H              With --world-png: time of day in hours [0..24)\n"
		          << "  --cam-x/y/z V --look-y-offset V --underground\n"
		          << "  --views               Export 2x2 multi-angle sheet (front/hero/side/rear)\n"
		          << "  --yaw D --pitch D --dist-scale F --fov D --light 0..2 --livery 0..2\n"
		          << "  --seed <uint64>       Override terrain seed (decimal or 0x hex) in scenarios / world-png\n"
		          << "  --no-floor --gizmo --no-mtl --ssaa --bg-black\n"
		          << "  --width N --height N --no-vsync --no-sbvh\n";
		return 0;
	}

	std::vector<size_t> targets;
	if (!asset_token.empty()) {
		const size_t found = FindAssetIndex(entries, asset_token);
		if (found >= entries.size()) {
			std::cerr << "Unknown asset '" << asset_token << "'. Use --list to inspect available assets.\n";
			return 1;
		}
		cfg.start_pos = found;
		targets.push_back(found);
	} else {
		for (size_t i = 0; i < entries.size(); ++i) targets.push_back(i);
	}

	if (render_world_png) {
		world_opts.assets_dir = paths.assets_dir;
		world_opts.width = cfg.width;
		world_opts.height = cfg.height;
		world_opts.enable_sbvh = cfg.enable_sbvh;
		return RunWorldRenderToPng(world_opts);
	}
	if (record_mp4) {
		vid_opts.base = png_opts;
		vid_opts.base.enable_sbvh = cfg.enable_sbvh;
		vid_opts.width = has_size_override ? cfg.width : 640;
		vid_opts.height = has_size_override ? cfg.height : 360;
		return RunRecordToMp4(entries, cfg.start_pos, paths.assets_dir, vid_opts);
	}
	if (render_png) {
		png_opts.width = cfg.width;
		png_opts.height = cfg.height;
		png_opts.enable_sbvh = cfg.enable_sbvh;
		return RunRenderToPng(entries, cfg.start_pos, paths.assets_dir, png_opts);
	}
	if (headless) {
		return RunHeadlessVerify(entries, targets, paths.assets_dir, cfg.enable_sbvh);
	}

	const std::string log_path = cli_log.empty()
		? (std::filesystem::path(paths.root_dir) / "asset_viewer.log").string()
		: cli_log;
	log::Init(log_path);
	log::InstallCrashHandlers();
	DG4_LOG_INFO("BOOT", "Digging Game 4 v", EngineVersionString(), " — 3D Asset Viewer starting (assets='", paths.assets_dir,
		"', shaders='", paths.shaders_dir, "', discovered=", entries.size(), ")");

	PrintControlsLegend(entries);
	cfg.assets_dir = paths.assets_dir;
	cfg.shaders_dir = paths.shaders_dir;

	int rc = 0;
	try {
		rc = RunAssetViewerGui(cfg, entries);
	} catch (const std::exception& e) {
		DG4_LOG_FATAL("CRASH", "Unhandled exception in asset_viewer: ", e.what());
		rc = 1;
	}

	log::Shutdown();
	return rc;
}
