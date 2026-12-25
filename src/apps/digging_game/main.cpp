#include "core/log.hpp"
#include "core/paths.hpp"
#include "core/version.hpp"
#include "apps/digging_game/game_app.hpp"

#include <cstdlib>
#include <exception>
#include <filesystem>
#include <iostream>
#include <string>

int main(int argc, char** argv) {
	dg4::AppConfig cfg;
	std::string cli_assets;
	std::string cli_shaders;
	std::string cli_log_file;

	for (int i = 1; i < argc; ++i) {
		const std::string arg = argv[i];
		if (arg == "--width" && i + 1 < argc) {
			cfg.width = std::atoi(argv[++i]);
		} else if (arg == "--height" && i + 1 < argc) {
			cfg.height = std::atoi(argv[++i]);
		} else if (arg == "--vsync") {
			cfg.vsync = true;
		} else if (arg == "--no-vsync") {
			cfg.vsync = false;
		} else if (arg == "--no-sbvh") {
			cfg.enable_sbvh = false;
		} else if (arg == "--seed" && i + 1 < argc) {
			cfg.world_seed = std::strtoull(argv[++i], nullptr, 0);
			cfg.has_explicit_seed = true;
		} else if (arg == "--assets" && i + 1 < argc) {
			cli_assets = argv[++i];
		} else if (arg == "--shaders" && i + 1 < argc) {
			cli_shaders = argv[++i];
		} else if (arg == "--log" && i + 1 < argc) {
			cli_log_file = argv[++i];
		} else if (arg == "--version" || arg == "-v") {
			std::cout << "Digging Game 4 v" << dg4::EngineVersionString() << "\n";
			return 0;
		} else if (arg == "--help" || arg == "-h") {
			std::cout << "Digging Game 4 v" << dg4::EngineVersionString() << "\n"
			          << "Options:\n"
			          << "  --version, -v  Print engine version (SemVer 2.0.0) and exit\n"
			          << "  --width N      Window width (default 1280)\n"
			          << "  --height N     Window height (default 720)\n"
			          << "  --vsync        Enable VSync\n"
			          << "  --no-sbvh      Disable SBVH spatial splits (object SAH only)\n"
			          << "  --seed N       Use explicit 64-bit world & terrain seed (decimal or 0x...)\n"
			          << "  --assets DIR   Assets directory (auto-detected if omitted)\n"
			          << "  --shaders DIR  Shaders directory (auto-detected if omitted)\n"
			          << "  --log FILE     Diagnostic log file path (default <root>/digging_game.log)\n"
			          << "Controls: W/A/S/D or Arrows to pilot/dig, T/G/F/H/R/Y camera, Z/X FoV, F1 reset camera, Esc quit\n";
			return 0;
		}
	}

	const dg4::ResolvedPaths paths = dg4::ResolveProjectPaths(
		argc > 0 ? argv[0] : "", cli_assets, cli_shaders, cli_log_file);
	cfg.asset_dir = paths.assets_dir;
	cfg.shader_dir = paths.shaders_dir;

	const bool log_ok = dg4::log::Init(paths.log_file, dg4::LogLevel::Debug);
	dg4::log::InstallCrashHandlers();

#if defined(_WIN32)
	const char* os_name = "Windows";
#elif defined(__linux__)
	const char* os_name = "Linux";
#else
	const char* os_name = "UnknownOS";
#endif

#if defined(NDEBUG)
	const char* build_cfg = "Release";
#else
	const char* build_cfg = "Debug";
#endif

	std::error_code cwd_ec;
	const std::string cwd = std::filesystem::current_path(cwd_ec).string();

	DG4_LOG_INFO("BOOT", "=== Digging Game 4 v", dg4::EngineVersionString(), " starting ===");
	DG4_LOG_INFO("BOOT", "Platform=", os_name, " | Build=", build_cfg, " | LogFile='", paths.log_file, "' (opened=", log_ok, ")");
	DG4_LOG_INFO("BOOT", "CWD='", cwd, "' | argv0='", (argc > 0 && argv[0] ? argv[0] : ""), "'");
	DG4_LOG_INFO("BOOT", "Resolved root='", paths.root_dir, "' (auto_found=", paths.found_project_root, ")");
	DG4_LOG_INFO("BOOT", "Assets='", cfg.asset_dir, "' | Shaders='", cfg.shader_dir, "'");

	int exit_code = 0;
	try {
		dg4::GameApp app;
		exit_code = app.Run(cfg);
	} catch (const std::exception& e) {
		DG4_LOG_FATAL("BOOT", "Uncaught std::exception: ", e.what());
		exit_code = 1;
	} catch (...) {
		DG4_LOG_FATAL("BOOT", "Uncaught unknown exception");
		exit_code = 1;
	}

	DG4_LOG_INFO("BOOT", "=== Digging Game 4 exiting (code=", exit_code, ") ===");
	dg4::log::Shutdown();
	return exit_code;
}
