#pragma once

#include "core/constants.hpp"

#include <cstddef>
#include <string>
#include <vector>

namespace dg4 {
namespace vis {

struct VisualizerConfig {
	int width = constants::kDefaultScreenWidth;
	int height = constants::kDefaultScreenHeight;
	bool vsync = true;
	bool enable_sbvh = true;
	bool debug_overlay = true;
	double init_time_scale = 1.0;
	size_t start_pos = 0;
	std::string assets_dir;
	std::string shaders_dir;
};

int RunPhysicsVisualizerGui(const VisualizerConfig& cfg, const std::vector<size_t>& active_indices);

} // namespace vis
} // namespace dg4
