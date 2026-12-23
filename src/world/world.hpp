#pragma once

#include "core/events.hpp"
#include "core/rng.hpp"
#include "render/render_scene.hpp"
#include "world/particles/particle_systems.hpp"
#include "world/pod/pod.hpp"
#include "world/props/static_prop.hpp"
#include "world/terrain/world_grid.hpp"

#include <cstdint>
#include <string>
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
	void ResetSimulation(uint64_t rng_seed = 0x20261223CAFEBABEULL);
	void ClearProps() { props_.clear(); chimney_emitters_.clear(); }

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

	const WorldEvents& LastFrameEvents() const { return last_frame_events_; }
	Rng& Random() { return rng_; }

private:
	WorldGrid terrain_;
	Pod pod_;
	GravelSystem gravels_;
	FumeSystem fumes_;
	std::vector<StaticProp> props_;
	std::vector<Vec3d> chimney_emitters_;
	double chimney_fume_accum_ = 0.0;

	Rng rng_;
	WorldEvents step_events_;
	WorldEvents last_frame_events_;
};

} // namespace dg4
