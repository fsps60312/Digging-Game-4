#pragma once

#include "core/events.hpp"
#include "core/rng.hpp"
#include "render/render_scene.hpp"
#include "world/particles/particle_systems.hpp"
#include "world/pod/pod.hpp"
#include "world/props/guard_rail_system.hpp"
#include "world/props/static_prop.hpp"
#include "world/props/traffic_cone_system.hpp"
#include "world/terrain/far_landscape_mesh.hpp"
#include "world/terrain/world_grid.hpp"

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace dg4 {

struct StepStats {
	int substeps = 0;
	double simulated_seconds = 0.0;
	double min_dt = 0.0;
	double max_dt = 0.0;
};

// Complete headless-testable 3D world simulation (zero OpenGL / OS window dependencies).
class World {
public:
	explicit World(uint64_t rng_seed = 0x20261223CAFEBABEULL);

	void InitRenderResources(RenderScene& scene, const std::string& asset_dir = "assets");
	// Loads station/prop index 0..5 (Gas, OreProcessing, Maintenance, Upgrade, Grocery, DangerSign x2) from in-memory OBJ/MTL.
	bool LoadStationFromMemory(int station_index, std::string_view obj_text, std::string_view mtl_text, RenderScene& scene);
	void ResetSimulation(uint64_t rng_seed = 0x20261223CAFEBABEULL);
	// Updates the terrain/sky generation seed in-place without resetting pod pose or active particles.
	void SetWorldSeed(uint64_t rng_seed);
	void ClearProps() {
		props_.clear();
		chimney_emitters_.clear();
		traffic_cones_.Clear();
		guard_rails_.Clear();
		terrain_.ClearStaticObstacles();
	}

	// Advances physics using CSRT's 4-phase adaptive substep loop.
	StepStats Advance(double frame_dt_seconds, const PodControlInput& input, const XYBounds& cull_bounds);

	// Extracts visible terrain, 3D props, articulated 3D pod, genuine 3D gravel & fume, and dynamic lights.
	void ExtractRenderScene(RenderScene& scene, const CameraState& camera, int viewport_w, int viewport_h);

	WorldGrid& Terrain() { return terrain_; }
	const WorldGrid& Terrain() const { return terrain_; }

	Pod& PlayerPod() { return pod_; }
	const Pod& PlayerPod() const { return pod_; }

	const GravelSystem& Gravels() const { return gravels_; }
	const FumeSystem& Fumes() const { return fumes_; }
	TrafficConeSystem& TrafficCones() { return traffic_cones_; }
	const TrafficConeSystem& TrafficCones() const { return traffic_cones_; }
	GuardRailSystem& GuardRails() { return guard_rails_; }
	const GuardRailSystem& GuardRails() const { return guard_rails_; }

	const WorldEvents& LastFrameEvents() const { return last_frame_events_; }
	Rng& Random() { return rng_; }
	uint64_t WorldSeed() const { return world_seed_; }

	// Day / night & procedural sky controls
	double TimeOfDay() const { return time_of_day_; }
	void SetTimeOfDay(double hours);
	void AdvanceTimeOfDay(double delta_hours);
	double DayCycleSpeed() const { return day_cycle_speed_; }
	void SetDayCycleSpeed(double hours_per_sec) { day_cycle_speed_ = hours_per_sec; }
	bool IsDayCyclePaused() const { return day_cycle_paused_; }
	void SetDayCyclePaused(bool paused) { day_cycle_paused_ = paused; }
	bool SkyEnabled() const { return sky_enabled_; }
	void SetSkyEnabled(bool enabled) { sky_enabled_ = enabled; }
	CuteSunController& CuteSun() { return cute_sun_; }
	const CuteSunController& CuteSun() const { return cute_sun_; }
	SkyEventController& SkyEvent() { return sky_event_; }
	const SkyEventController& SkyEvent() const { return sky_event_; }
	const Vec3d& LastCameraPos() const { return last_camera_pos_; }
	void SetLastCameraPos(const Vec3d& pos) { last_camera_pos_ = pos; has_camera_pos_ = true; }

private:
	WorldGrid terrain_;
	FarLandscapeMesh far_landscape_;
	Pod pod_;
	GravelSystem gravels_;
	FumeSystem fumes_;
	TrafficConeSystem traffic_cones_;
	GuardRailSystem guard_rails_;
	std::vector<StaticProp> props_;
	std::vector<Vec3d> chimney_emitters_;
	double chimney_fume_accum_ = 0.0;

	bool sky_enabled_ = true;
	bool day_cycle_paused_ = false;
	double time_of_day_ = 15.0;             // hours [0, 24); starts in warm afternoon light
	double day_cycle_speed_ = 24.0 / 240.0; // full 24h cycle every 4 minutes
	double cloud_time_ = 0.0;
	uint64_t world_seed_ = sky::kDefaultTerrainSeed;
	float landscape_seed_ = 0.0f;
	Vec3i soil_texture_{ -1, -1, -1 };
	CuteSunController cute_sun_{};
	SkyEventController sky_event_{};
	uint32_t cute_sun_rng_ = 0x51A7F00Du;
	Vec3d last_camera_pos_{ 0.0, 0.0, 47.434 };
	bool has_camera_pos_ = false;

	Rng rng_;
	WorldEvents step_events_;
	WorldEvents last_frame_events_;
};

} // namespace dg4
