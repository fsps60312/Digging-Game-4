#pragma once

#include "core/rng.hpp"
#include "tools/asset_viewer/asset_catalog.hpp"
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

int RunHeadlessVerify(std::vector<AssetEntry>& entries, const std::vector<size_t>& targets, bool enable_sbvh);

} // namespace viewer
} // namespace dg4
