#pragma once

#include "apps/asset_viewer/asset_catalog.hpp"
#include "apps/asset_viewer/studio_scene.hpp"
#include "apps/asset_viewer/verification_scenarios.hpp"
#include "apps/physics_visualizer/scenarios/debug_overlay.hpp"
#include "apps/physics_visualizer/scenarios/scenario.hpp"
#include "core/math.hpp"
#include "render/camera_controller.hpp"
#include "render/cpu_raytracer.hpp"
#include "render/hud_overlay.hpp"
#include "render/render_scene.hpp"
#include "render/video_recorder.hpp"
#include "world/world.hpp"

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace dg4 {

// Unified headless NDJSON agent controller spanning game, physics_visualizer, and asset_viewer.
// Zero OpenGL / OS window / external C++ library dependencies.
class AgentSession {
public:
	explicit AgentSession(std::string default_assets_dir = "assets");

	// Parses one JSON command line and returns one compact JSON response line (no trailing newline).
	// Sets `*out_quit = true` when handling a "quit" command.
	std::string HandleCommand(const std::string& json_line, bool* out_quit = nullptr);

private:
	enum class Mode { Game, Physics, Asset };
	enum class CamMode { Follow, Fixed, Orbit };

	void EnsureModeReady(Mode mode, const std::string& assets_dir);
	void BuildAndRender(int w, int h, bool ssaa, std::vector<uint8_t>& out_rgba);
	void UpdateCameraForStep(double dt, double orbit_deg_per_sec);
	void ApplyFixedCameraLerp();
	std::string BuildTelemetryJson(bool ok, const std::string& error = "",
		int blocks_destroyed = 0, int impacts = 0) const;

	std::string assets_dir_;
	Mode mode_ = Mode::Game;
	CamMode cam_mode_ = CamMode::Follow;

	int width_ = 640;
	int height_ = 360;
	int fps_ = 24;
	bool enable_sbvh_ = true;
	bool ssaa_ = false;
	uint64_t seed_ = sky::kDefaultTerrainSeed;

	// Game & Physics mode state
	std::unique_ptr<RenderScene> world_scene_;
	std::unique_ptr<World> world_;
	CameraController follow_cam_;
	ScenarioRunner scenario_runner_;
	PhysicsDebugOverlay debug_overlay_;
	bool show_debug_overlay_ = true;
	bool world_initialized_ = false;
	std::string loaded_world_assets_;

	// Asset mode state
	std::unique_ptr<RenderScene> asset_scene_;
	std::unique_ptr<viewer::StudioScene> studio_;
	std::unique_ptr<viewer::WorldScenarioSession> world_scenario_session_;
	std::vector<viewer::AssetEntry> asset_entries_;
	size_t active_asset_idx_ = 0;
	bool assets_discovered_ = false;
	viewer::StudioDisplayOptions studio_opts_;
	viewer::Bounds3d asset_bounds_;
	double asset_radius_ = 4.0;
	Vec3d asset_target_{ 0.0, 0.0, 0.0 };
	CameraState scenario_cam_;

	// Camera waypoint / orbit parameters
	Vec3d cam_pos_{ 3.0, -15.0, 42.0 };
	Vec3d cam_look_at_{ 3.0, -17.0, 0.0 };
	double cam_fov_deg_ = 60.0;
	Vec3d cam_lerp_start_pos_{ 0.0, 0.0, 0.0 };
	Vec3d cam_lerp_start_look_{ 0.0, 0.0, 0.0 };
	double cam_lerp_start_fov_ = 60.0;
	Vec3d cam_lerp_end_pos_{ 0.0, 0.0, 0.0 };
	Vec3d cam_lerp_end_look_{ 0.0, 0.0, 0.0 };
	double cam_lerp_end_fov_ = 60.0;
	int cam_lerp_frame_ = 0;
	int cam_lerp_total_ = 0;

	double orbit_yaw_deg_ = 31.5;
	double orbit_pitch_deg_ = 17.2;
	double orbit_dist_scale_ = 2.55;

	// Rendering & recording
	CpuRaytracer raytracer_;
	VideoRecorder recorder_;
	HudOverlay caption_hud_;
	std::string caption_pos_ = "top";
	uint64_t frame_index_ = 0;
	double sim_time_ = 0.0;
	int last_tris_ = 0;
	int last_bvh4_ = 0;
};

} // namespace dg4
