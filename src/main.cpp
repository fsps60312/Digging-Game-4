#include "game/game_app.hpp"

#include <cstdlib>
#include <iostream>
#include <string>

int main(int argc, char** argv) {
	dg4::AppConfig cfg;
	for (int i = 1; i < argc; ++i) {
		const std::string arg = argv[i];
		if (arg == "--width" && i + 1 < argc) {
			cfg.width = std::atoi(argv[++i]);
		} else if (arg == "--height" && i + 1 < argc) {
			cfg.height = std::atoi(argv[++i]);
		} else if (arg == "--vsync") {
			cfg.vsync = true;
		} else if (arg == "--no-sbvh") {
			cfg.enable_sbvh = false;
		} else if (arg == "--assets" && i + 1 < argc) {
			cfg.asset_dir = argv[++i];
		} else if (arg == "--shaders" && i + 1 < argc) {
			cfg.shader_dir = argv[++i];
		} else if (arg == "--help" || arg == "-h") {
			std::cout << "Digging Game 4\n"
			          << "Options:\n"
			          << "  --width N      Window width (default 1280)\n"
			          << "  --height N     Window height (default 720)\n"
			          << "  --vsync        Enable VSync\n"
			          << "  --no-sbvh      Disable SBVH spatial splits (object SAH only)\n"
			          << "  --assets DIR   Assets directory (default assets)\n"
			          << "  --shaders DIR  Shaders directory (default shaders)\n"
			          << "Controls: W/A/S/D or Arrows to pilot/dig, T/G/F/H/R/Y camera, Z/X FoV, F1 reset camera, Esc quit\n";
			return 0;
		}
	}

	dg4::GameApp app;
	return app.Run(cfg);
}
