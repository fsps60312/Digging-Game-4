#include "apps/demo_recorder/agent_session.hpp"

#include "core/paths.hpp"
#include "core/version.hpp"

#include <fstream>
#include <iostream>
#include <string>

int main(int argc, char** argv) {
	using namespace dg4;

	bool agent_mode = false;
	std::string script_path;
	std::string cli_assets;

	for (int i = 1; i < argc; ++i) {
		const std::string arg = argv[i];
		if (arg == "--agent") {
			agent_mode = true;
		} else if (arg == "--script" && i + 1 < argc) {
			script_path = argv[++i];
		} else if (arg == "--assets" && i + 1 < argc) {
			cli_assets = argv[++i];
		} else if (arg == "--version" || arg == "-v") {
			std::cout << "Digging Game 4 Demo Agent v" << EngineVersionString() << "\n";
			return 0;
		} else if (arg == "--help" || arg == "-h") {
			std::cout << "Digging Game 4 v" << EngineVersionString() << " — Headless Demo Recorder & Agent Interface\n"
			          << "Usage:\n"
			          << "  dg4_agent --agent [--assets <dir>]          Interactive NDJSON over stdin/stdout\n"
			          << "  dg4_agent --script <file.jsonl> [--assets]  Execute JSONL storyboard and exit\n"
			          << "  dg4_agent --version | --help\n"
			          << "Commands: init, record_start, record_stop, step, state, snapshot, caption,\n"
			          << "          set_time, set_livery, set_seed, set_pod_pose, set_camera,\n"
			          << "          trigger_sky_event, set_sun_preset, load_scenario, load_asset, reset, quit\n";
			return 0;
		}
	}

	const ResolvedPaths paths = ResolveProjectPaths(argc > 0 ? argv[0] : "", cli_assets, "", "");
	AgentSession session(paths.assets_dir);

	if (!script_path.empty()) {
		std::ifstream ifs(script_path);
		if (!ifs) {
			std::cerr << "Failed to open storyboard script: " << script_path << "\n";
			return 1;
		}
		std::string line;
		int line_no = 0;
		while (std::getline(ifs, line)) {
			++line_no;
			const size_t first = line.find_first_not_of(" \t\r\n");
			if (first == std::string::npos || line[first] == '#') continue;
			bool quit = false;
			const std::string resp = session.HandleCommand(line, &quit);
			std::cout << resp << "\n" << std::flush;
			if (resp.find("\"ok\":false") != std::string::npos) {
				std::cerr << "Storyboard error at line " << line_no << ": " << resp << "\n";
				return 1;
			}
			if (quit) break;
		}
		return 0;
	}

	if (agent_mode) {
		std::string line;
		while (std::getline(std::cin, line)) {
			const size_t first = line.find_first_not_of(" \t\r\n");
			if (first == std::string::npos) continue;
			bool quit = false;
			const std::string resp = session.HandleCommand(line, &quit);
			std::cout << resp << "\n" << std::flush;
			if (quit) break;
		}
		return 0;
	}

	std::cerr << "Specify --agent or --script <file.jsonl>. Use --help for details.\n";
	return 1;
}
