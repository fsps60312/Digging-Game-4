#include "tools/physics_visualizer/visualizer_cli.hpp"

#include "core/version.hpp"
#include "render/render_scene.hpp"
#include "tools/physics_visualizer/scenarios/scenario.hpp"

#include <cstdio>
#include <iostream>

namespace dg4 {
namespace vis {

void PrintScenarioList(const std::vector<size_t>& active_indices, size_t current_pos) {
	const auto& all = GetAllPhysicsScenarios();
	std::cout << "\nScenarios (" << active_indices.size() << " total):\n";
	for (size_t pos = 0; pos < active_indices.size(); ++pos) {
		const auto& sc = all[active_indices[pos]];
		const char* marker = (pos == current_pos) ? "->" : "  ";
		std::printf(" %s [%2d] (%-10s) %-26s [%-16s] %s\n",
			marker, sc.id, sc.category.c_str(), sc.name.c_str(), sc.slug.c_str(), sc.description.c_str());
	}
	std::cout << "\n";
}

void PrintControlsLegend(const std::vector<size_t>& active_indices) {
	std::cout << "\n=== Digging Game 4 v" << EngineVersionString() << " — 3D Physics Simulation Visualizer ===\n";
	PrintScenarioList(active_indices);
	std::cout << "Controls:\n"
	          << "  [ / ] or P / N   Previous / Next scenario (scales to any scenario count)\n"
	          << "  PageUp / PageDn  Previous / Next page of 10 scenarios (or Tab for next page)\n"
	          << "  1..9, 0          Quick-jump to slot 1..10 on current page\n"
	          << "  L                Print full scenario list to console\n"
	          << "  ? (or /)         Toggle on-screen help overlay (+ print controls to console)\n"
	          << "  Space            Pause / Resume\n"
	          << "  E / Q            Single-step 1/60s (E) or micro-step 1/240s (Q) while paused\n"
	          << "  F2 / F3 / F4     Time scale slower / faster (0.1x..2.0x) / reset 1.0x\n"
	          << "  F5               Reset current scenario\n"
	          << "  F6               Toggle genuine 3D physics debug overlay (vel/force/springs/contacts)\n"
	          << "  F7               Toggle Manual Pilot (W/A/S/D) vs Scripted Scenario\n"
	          << "  F8               Toggle 3D Orbit Camera vs Smooth Follow Camera\n"
	          << "  T/G/F/H/R/Y      Camera move (Follow) or Zoom/Yaw/Pitch (Orbit)\n"
	          << "  Z / X            Adjust FoV | F1 Reset Camera | Esc Close Help / Quit\n\n";
}

std::string BuildVisualizerHelpOverlay(const std::vector<size_t>& active_indices, size_t active_pos, size_t page_size) {
	const auto& all = GetAllPhysicsScenarios();
	const auto& sc = all[active_indices[active_pos]];
	const size_t total = active_indices.size();
	const size_t page = active_pos / page_size + 1;
	const size_t total_pages = (total + page_size - 1) / page_size;

	std::string s;
	s += "# PHYSICS VISUALIZER v" + std::string(EngineVersionString()) + " HELP  (#" + std::to_string(sc.id) + "/" + std::to_string(total) + " " + sc.name + ")\n";
	s += "[ / ] or P / N     Previous / Next scenario (wraps 1.." + std::to_string(total) + ")\n";
	s += "PgUp / PgDn / Tab  Previous / Next page (Page " + std::to_string(page) + "/" + std::to_string(total_pages) + ")\n";
	s += "1..9, 0            Quick-jump to slot 1..10 on current page\n";
	s += "L                  Print full scenario catalog to console\n";
	s += "---\n";
	s += "Space              Pause / Resume simulation\n";
	s += "E / Q              Single-step 1/60s (E) or 1/240s (Q) paused\n";
	s += "F2 / F3 / F4       Time scale slower / faster / reset 1.0x\n";
	s += "F5                 Reset active scenario\n";
	s += "---\n";
	s += "F6                 Toggle 3D physics debug overlay\n";
	s += "F7                 Toggle Manual (W/A/S/D) vs Scripted pilot\n";
	s += "F8                 Toggle 3D Orbit vs Smooth Follow camera\n";
	s += "T/G F/H R/Y Z/X    Camera zoom / orbit-pan / pitch / FoV\n";
	s += "F1                 Reset camera view\n";
	s += "---\n";
	s += "? (or /)           Toggle this help overlay\n";
	s += "Esc                Close help / Quit visualizer\n";
	s += "* Category: " + sc.category + " | Press ? or Esc to close";
	return s;
}

int RunHeadlessSuite(const std::string& asset_dir, const std::vector<size_t>& indices) {
	RenderScene scene;
	int failures = 0;

	std::cout << "=== Digging Game 4 — Headless Physics Scenario Suite (" << indices.size() << " scenario(s)) ===\n";
	for (size_t idx : indices) {
		std::string report;
		const bool ok = RunScenarioHeadless(idx, scene, asset_dir, report);
		std::cout << "  " << report << "\n";
		if (!ok) ++failures;
	}
	if (failures == 0) {
		std::cout << "ALL SCENARIOS PASSED!\n";
		return 0;
	}
	std::cerr << failures << " SCENARIO(S) FAILED!\n";
	return 1;
}

} // namespace vis
} // namespace dg4
