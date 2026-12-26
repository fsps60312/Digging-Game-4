#pragma once

#include "core/rng.hpp"
#include "apps/asset_viewer/asset_catalog.hpp"
#include "world/particles/particle_systems.hpp"
#include "world/pod/pod.hpp"

#include <cstdint>
#include <vector>

namespace dg4 {
namespace viewer {

struct StudioMaterials {
	int32_t floor_light = 0;
	int32_t floor_dark = 0;
	int32_t axis_x = 0;
	int32_t axis_y = 0;
	int32_t axis_z = 0;
	int32_t bbox_wire = 0;
	int32_t nozzle = 0;
};

struct StudioDisplayOptions {
	int light_preset = 0; // 0=Studio, 1=Headlight, 2=Dramatic
	bool use_mtl = true;
	bool show_floor = true;
	bool show_gizmo = false;
	bool pod_spin_prop = true;
	double pod_drill_target = 1.0;
	double pod_track_speed = 4.0;
	bool pod_facing_left = false;
	bool particles_paused = false;
};

// Headless 3D studio scene builder (zero OpenGL / OS window dependencies).
// Shared between interactive ViewerApp and --headless BVH4 verification.
class StudioScene {
public:
	void Init(RenderScene& scene);
	void SetPodLivery(RenderScene& scene, PodLivery livery);
	PodLivery CurrentPodLivery() const { return pod_.Livery(); }
	Bounds3d ComputeAssetBounds(AssetEntry& entry, std::vector<AssetEntry>& all_entries, RenderScene& scene);
	void UpdateAnimations(double dt, AssetKind active_kind, const StudioDisplayOptions& opts);
	void BuildFrame(RenderScene& scene, AssetEntry& active, std::vector<AssetEntry>& all_entries,
		const Bounds3d& asset_bounds, double asset_radius, const Vec3d& cam_target,
		const StudioDisplayOptions& opts);

	uint32_t NextSeed() { return rng_.NextU32(); }

private:
	StudioMaterials mtls_{};
	Pod pod_;
	GravelSystem gravels_;
	FumeSystem fumes_;
	Rng rng_{ 2026 };
	double particle_emit_accum_ = 0.0;
};

struct PngExportOptions {
	std::string output_path;
	int width = 800;
	int height = 500;
	bool enable_sbvh = true;
	bool quad_views = false;   // 2x2 contact sheet: front, 3/4 hero, side, rear-elevated
	bool ssaa_2x = false;
	bool sky_gradient = true;
	double yaw_deg = 31.5;     // default hero 3/4 angle
	double pitch_deg = 17.2;
	double dist_scale = 2.55;
	double fov_deg = 52.0;
	int livery_index = 0;      // 0=Deep-Earth Rig, 1=Cobalt Vanguard, 2=Crimson Rescue
	bool has_time_override = false;
	double time_override = 15.0;
	bool has_fov_override = false;
	bool has_seed_override = false;
	uint64_t seed_override = sky::kDefaultTerrainSeed;
	StudioDisplayOptions display;
};

struct WorldPngOptions {
	std::string output_path;
	std::string assets_dir = "assets";
	int width = 960;
	int height = 540;
	bool enable_sbvh = true;
	bool ssaa_2x = false;
	bool tod_sheet = false; // 2x2 contact sheet: Dawn, Noon, Sunset, Night
	double time_of_day = 15.0;
	double cam_x = 3.0;
	double cam_y = -15.0;
	double cam_z = 42.0;
	double look_y_offset = -2.0;
	double fov_deg = 60.0;
	bool underground = false; // preset: drop pod & camera into underground caves
	int sun_expr = -1;        // -1 = default animated idle, 0..7 = force CuteSunMode preset
	bool sun_sheet = false;   // 2x2 close-up contact sheet of cute sun expressions
	bool sun_react = false;   // trigger pod-reactive facing for visual verification
	int sky_event = 0;        // 0=none, 1=Rocket, 2=Fireworks, 3=Meteor
	bool has_seed_override = false;
	uint64_t seed_override = sky::kDefaultTerrainSeed;
};

struct VideoExportOptions {
	std::string output_path;
	std::string frames_dir;
	int width = 640;
	int height = 360;
	int fps = 24;
	double duration_sec = 4.0;
	double orbit_deg = 360.0;
	int crf = 20;
	bool live_play = true;
	std::string caption;
	PngExportOptions base;
};

int RunHeadlessVerify(std::vector<AssetEntry>& entries, const std::vector<size_t>& targets,
	const std::string& assets_dir, bool enable_sbvh);
int RunRenderToPng(std::vector<AssetEntry>& entries, size_t target_idx,
	const std::string& assets_dir, const PngExportOptions& opts);
int RunWorldRenderToPng(const WorldPngOptions& opts);
int RunRecordToMp4(std::vector<AssetEntry>& entries, size_t target_idx,
	const std::string& assets_dir, const VideoExportOptions& opts);

} // namespace viewer
} // namespace dg4
