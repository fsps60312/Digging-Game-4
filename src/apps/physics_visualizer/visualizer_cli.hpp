#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace dg4 {
namespace vis {

constexpr size_t kPageSize = 10;

struct PhysicsVideoOptions {
	std::string output_path;
	std::string frames_dir;
	int width = 640;
	int height = 360;
	int fps = 30;
	double duration_sec = 0.0; // 0 = scenario default_duration
	double time_scale = 1.0;
	int crf = 20;
	bool debug_overlay = true;
	bool enable_sbvh = true;
	std::string caption;
};

void PrintScenarioList(const std::vector<size_t>& active_indices, size_t current_pos = SIZE_MAX);
void PrintControlsLegend(const std::vector<size_t>& active_indices);
std::string BuildVisualizerHelpOverlay(const std::vector<size_t>& active_indices, size_t active_pos, size_t page_size);
int RunHeadlessSuite(const std::string& asset_dir, const std::vector<size_t>& indices);
int RunRecordScenarioToMp4(const std::string& asset_dir, size_t scenario_idx, const PhysicsVideoOptions& opts);

} // namespace vis
} // namespace dg4
