#pragma once

#include <filesystem>
#include <string>
#include <vector>

namespace dg4 {

struct ResolvedPaths {
	std::string root_dir;
	std::string assets_dir;
	std::string shaders_dir;
	std::string log_file;
	bool found_project_root = false;
};

// Walks up parent directories from CWD and argv[0] so running from Visual Studio 2026
// (e.g. out/build/x64-Release/) or build/Release/ automatically locates shaders/ and assets/.
inline ResolvedPaths ResolveProjectPaths(const char* argv0,
	const std::string& cli_assets,
	const std::string& cli_shaders,
	const std::string& cli_log_file) {

	namespace fs = std::filesystem;
	ResolvedPaths out;

	auto is_project_root = [](const fs::path& dir) -> bool {
		std::error_code ec;
		return fs::exists(dir / "shaders" / "raytrace.comp", ec) &&
		       fs::exists(dir / "assets", ec);
	};

	std::vector<fs::path> seeds;
	{
		std::error_code ec;
		fs::path cwd = fs::current_path(ec);
		if (!ec) seeds.push_back(cwd);
	}
	if (argv0 && argv0[0] != '\0') {
		std::error_code ec;
		fs::path exe = fs::weakly_canonical(fs::path(argv0), ec);
		if (!ec && exe.has_parent_path()) {
			seeds.push_back(exe.parent_path());
		}
	}

	fs::path found_root;
	for (const fs::path& seed : seeds) {
		fs::path cur = seed;
		for (int depth = 0; depth <= 6; ++depth) {
			if (is_project_root(cur)) {
				found_root = cur;
				out.found_project_root = true;
				break;
			}
			if (!cur.has_parent_path() || cur.parent_path() == cur) break;
			cur = cur.parent_path();
		}
		if (out.found_project_root) break;
	}

	if (!out.found_project_root) {
		std::error_code ec;
		found_root = fs::current_path(ec);
	}

	out.root_dir = found_root.string();
	out.assets_dir = cli_assets.empty() ? (found_root / "assets").string() : cli_assets;
	out.shaders_dir = cli_shaders.empty() ? (found_root / "shaders").string() : cli_shaders;
	out.log_file = cli_log_file.empty() ? (found_root / "digging_game.log").string() : cli_log_file;
	return out;
}

} // namespace dg4
