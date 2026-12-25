#pragma once

#include "tools/asset_viewer/asset_catalog.hpp"

#include <cstddef>
#include <string>
#include <vector>

namespace dg4 {
namespace viewer {

struct ViewerConfig {
	int width = 1100;
	int height = 700;
	bool vsync = true;
	bool enable_sbvh = true;
	size_t start_pos = 0;
	std::string assets_dir = "assets";
	std::string shaders_dir;
};

int RunAssetViewerGui(const ViewerConfig& cfg, std::vector<AssetEntry>& entries);

} // namespace viewer
} // namespace dg4
