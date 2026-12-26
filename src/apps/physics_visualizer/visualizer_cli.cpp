#include "apps/physics_visualizer/visualizer_cli.hpp"

#include "core/version.hpp"
#include "render/camera_controller.hpp"
#include "render/cpu_raytracer.hpp"
#include "render/hud_overlay.hpp"
#include "render/render_scene.hpp"
#include "render/video_recorder.hpp"
#include "apps/physics_visualizer/scenarios/debug_overlay.hpp"
#include "apps/physics_visualizer/scenarios/scenario.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <iomanip>
#include <iostream>
#include <sstream>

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

int RunRecordScenarioToMp4(const std::string& asset_dir, size_t scenario_idx, const PhysicsVideoOptions& opts) {
	const auto& all = GetAllPhysicsScenarios();
	if (scenario_idx >= all.size()) {
		std::cerr << "Invalid scenario index for MP4 recording.\n";
		return 1;
	}
	const auto& sc = all[scenario_idx];
	const int out_w = std::max(64, opts.width & ~1);
	const int out_h = std::max(64, opts.height & ~1);
	const int fps = std::max(1, opts.fps);
	const double dur = opts.duration_sec > 0.0 ? opts.duration_sec : sc.default_duration;
	const int total_frames = std::max(1, static_cast<int>(std::round(std::max(0.1, dur) * fps)));
	const double dt = (1.0 / static_cast<double>(fps)) * std::max(0.05, opts.time_scale);

	VideoRecorderOptions rec_opts;
	rec_opts.output_path = opts.output_path;
	rec_opts.frames_dir = opts.frames_dir;
	rec_opts.width = out_w;
	rec_opts.height = out_h;
	rec_opts.fps = fps;
	rec_opts.crf = opts.crf;
	VideoRecorder recorder;
	std::string err;
	if (!recorder.Open(rec_opts, &err)) {
		std::cerr << "Failed to open VideoRecorder: " << err << "\n";
		return 1;
	}

	RenderScene scene;
	World world;
	world.InitRenderResources(scene, asset_dir);
	PhysicsDebugOverlay dbg;
	dbg.RegisterMaterials(scene);
	ScenarioRunner runner;
	runner.LoadScenario(scenario_idx, world);
	CameraController cam;
	cam.State().position = world.PlayerPod().Body().position + Vec3d(0.0, 2.0, 34.0);

	CpuRaytracer raytracer;
	CpuRenderOptions ropts;
	ropts.width = out_w;
	ropts.height = out_h;
	ropts.enable_sbvh = opts.enable_sbvh;
	std::vector<uint8_t> rgba;
	HudOverlay hud;

	for (int f = 0; f < total_frames; ++f) {
		const XYBounds cull = WorldGrid::ComputeVisibleXYBounds(cam.State(), out_w, out_h);
		if (f > 0) runner.Step(dt, world, cull);
		cam.UpdateFollow(world.PlayerPod().Body().position, world.PlayerPod().Body().velocity, dt);
		world.ExtractRenderScene(scene, cam.State(), out_w, out_h);
		if (opts.debug_overlay) dbg.EmitTriangles(scene.Triangles(), world);
		ropts.frame_seed = static_cast<uint32_t>(f);
		raytracer.Render(scene, ropts, rgba);

		std::ostringstream oss;
		if (!opts.caption.empty()) {
			oss << opts.caption << "\n";
		} else {
			oss << "# [" << sc.id << "] " << sc.name << " (" << sc.slug << ")\n";
		}
		const auto& m = runner.Metrics();
		const double spd = Length(world.PlayerPod().Body().velocity);
		oss << std::fixed << std::setprecision(2)
		    << "* t=" << m.elapsed << "s  v=" << spd << " m/s  blocks=" << m.blocks_destroyed
		    << "  impacts=" << m.pod_impacts;
		hud.SetText(oss.str());
		CompositeHudOverlay(rgba, out_w, out_h, hud, 12, 12);

		if (!recorder.WriteFrame(rgba, &err)) {
			std::cerr << "Failed writing frame " << f << ": " << err << "\n";
			return 1;
		}
	}

	if (!recorder.Close(&err)) {
		std::cerr << "Failed finalizing video: " << err << "\n";
		return 1;
	}
	std::cout << "Recorded scenario #" << sc.id << " [" << sc.slug << "] ("
	          << recorder.FrameCount() << " frames, " << std::fixed << std::setprecision(2)
	          << recorder.DurationSeconds() << "s, " << recorder.OutputBytes() << " B) -> "
	          << recorder.OutputPath() << "\n";
	return 0;
}

} // namespace vis
} // namespace dg4
