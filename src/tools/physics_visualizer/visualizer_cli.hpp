#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace dg4 {
namespace vis {

constexpr size_t kPageSize = 10;

void PrintScenarioList(const std::vector<size_t>& active_indices, size_t current_pos = SIZE_MAX);
void PrintControlsLegend(const std::vector<size_t>& active_indices);
std::string BuildVisualizerHelpOverlay(const std::vector<size_t>& active_indices, size_t active_pos, size_t page_size);
int RunHeadlessSuite(const std::string& asset_dir, const std::vector<size_t>& indices);

} // namespace vis
} // namespace dg4
