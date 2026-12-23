#include "world/world.hpp"

#include "core/constants.hpp"
#include "core/log.hpp"

#include <algorithm>
#include <cfloat>

namespace dg4 {

World::World(uint64_t rng_seed)
	: terrain_(Vec3d(0.0, 0.0, -constants::kBlockDepth * 0.5)),
	  pod_(PodStats{}),
	  rng_(rng_seed) {
	terrain_.SetDefaultDiggingGame2Generator(rng_seed);
}

void World::InitRenderResources(RenderScene& scene, const std::string& asset_dir) {
	terrain_.RegisterDefaultBlocks(&scene, asset_dir + "/textures/blocks");
	pod_.RegisterMaterials(scene);
	gravels_.RegisterMaterials(scene);
	fumes_.RegisterMaterials(scene);

	// Load surface station 3D models at their Digging Game 2 surface Ground foundations
	props_.clear();
	chimney_emitters_.clear();
	{
		StaticProp gas_station;
		const Mat4d gas_xform =
			Translate(Vec3d(0.0, -4.0 * constants::kBlockHeight, -1.5 * constants::kBlockDepth)) *
			Rotate(Vec3d(0.0, 1.0, 0.0), constants::kHalfPi);
		std::string err;
		if (gas_station.LoadFromObj(asset_dir + "/models/gas_station/GasStation.obj", gas_xform, 0, &err)) {
			DG4_LOG_INFO("WORLD", "Loaded GasStation (", gas_station.TriangleCount(), " triangles)");
			props_.push_back(std::move(gas_station));
		} else {
			DG4_LOG_WARN("WORLD", "Failed to load GasStation: ", err);
		}
	}
	{
		// Ore Processing Zone sits on the Digging Game 2 station foundation at gx = -15 (x = -87.0)
		StaticProp ore_zone;
		const Vec3d ore_origin((-15.0 + 0.5) * constants::kBlockWidth, -4.0 * constants::kBlockHeight, -10.5);
		const Mat4d ore_xform = Translate(ore_origin);
		std::string err;
		if (ore_zone.LoadFromObj(asset_dir + "/models/ore_processing_zone/OreProcessingZone.obj",
			ore_xform, 0, &err, &scene, true)) {
			DG4_LOG_INFO("WORLD", "Loaded OreProcessingZone (", ore_zone.TriangleCount(), " triangles)");
			props_.push_back(std::move(ore_zone));
			// 3 stepped chimney tops (matching OreProcessingZone.obj local coordinates)
			chimney_emitters_.push_back(ore_origin + Vec3d(-2.2, 14.3, -1.8));
			chimney_emitters_.push_back(ore_origin + Vec3d( 1.6, 16.1, -1.8));
			chimney_emitters_.push_back(ore_origin + Vec3d( 5.6, 17.9, -1.8));
		} else {
			DG4_LOG_WARN("WORLD", "Failed to load OreProcessingZone: ", err);
		}
	}
}

void World::ResetSimulation(uint64_t rng_seed) {
	rng_.Seed(rng_seed);
	terrain_.SetDefaultDiggingGame2Generator(rng_seed);
	gravels_.Clear();
	fumes_.Clear();
	chimney_fume_accum_ = 0.0;
	step_events_.Clear();
	last_frame_events_.Clear();
	pod_.Stats() = PodStats{};
	pod_.ResetPose(Vec3d(0.0, 0.0, 0.0));
}

StepStats World::Advance(double frame_dt_seconds, const PodControlInput& input, const XYBounds& cull_bounds) {
	StepStats stats;
	last_frame_events_.Clear();
	if (frame_dt_seconds <= 0.0) return stats;

	double remaining = std::min(frame_dt_seconds, 0.05);
	stats.min_dt = DBL_MAX;
	stats.max_dt = 0.0;

	while (remaining > 1e-9) {
		// Phase 1: Reset forces
		pod_.ResetForces();
		gravels_.ResetForces();

		// Phase 2: Compute forces
		pod_.ComputeForces(input);
		gravels_.ComputeForces();

		// Phase 3: Compute synchronized adaptive dt across all dynamic bodies
		const double safe_dt = pod_.GetMaxSafeDt(remaining);
		const double dt = std::min(remaining, std::max(safe_dt, 1e-6));

		// Phase 4: Integrate velocity -> integrate position & resolve contacts
		pod_.UpdateVelocity(dt, input);
		gravels_.UpdateVelocity(dt);

		step_events_.Clear();
		pod_.UpdatePosition(dt, input, terrain_, step_events_, rng_);
		gravels_.UpdatePosition(dt, cull_bounds);
		fumes_.UpdatePosition(dt);

		// Consume emitted events to spawn genuine 3D particles & forward events to callers
		for (const auto& ev : step_events_.gravel_spawns) {
			gravels_.Spawn(ev.position, ev.velocity, rng_);
			last_frame_events_.gravel_spawns.push_back(ev);
		}
		for (const auto& ev : step_events_.fume_spawns) {
			fumes_.Spawn(ev, rng_);
			last_frame_events_.fume_spawns.push_back(ev);
		}
		for (const auto& ev : step_events_.blocks_destroyed) {
			last_frame_events_.blocks_destroyed.push_back(ev);
		}
		for (const auto& ev : step_events_.pod_impacts) {
			last_frame_events_.pod_impacts.push_back(ev);
		}

		remaining -= dt;
		stats.substeps++;
		stats.simulated_seconds += dt;
		stats.min_dt = std::min(stats.min_dt, dt);
		stats.max_dt = std::max(stats.max_dt, dt);
	}

	// Emit genuine 3D chimney smoke puffs from visible surface stations (e.g. Ore Processing Zone)
	if (!chimney_emitters_.empty()) {
		chimney_fume_accum_ += stats.simulated_seconds * 6.0;
		while (chimney_fume_accum_ >= 1.0) {
			chimney_fume_accum_ -= 1.0;
			const Vec3d& mouth = chimney_emitters_[static_cast<size_t>(rng_.NextU32() % chimney_emitters_.size())];
			if (mouth.x >= cull_bounds.x_min - 25.0 && mouth.x <= cull_bounds.x_max + 25.0 &&
			    mouth.y >= cull_bounds.y_min - 25.0 && mouth.y <= cull_bounds.y_max + 25.0) {
				fumes_.Spawn({
					mouth,
					Vec3d(rng_.Range(0.4, 1.4), rng_.Range(2.4, 3.8), rng_.Range(-0.4, 0.4)),
					0.65, 2.4, 0.24, 3.2
				}, rng_);
			}
		}
	}

	if (stats.substeps == 0) stats.min_dt = 0.0;
	return stats;
}

void World::ExtractRenderScene(RenderScene& scene, const CameraState& camera, int viewport_w, int viewport_h) {
	scene.BeginFrame();
	scene.Camera() = camera;

	const XYBounds visible = WorldGrid::ComputeVisibleXYBounds(camera, viewport_w, viewport_h);
	auto& tris = scene.Triangles();

	terrain_.EmitVisibleTriangles(tris, visible);
	for (const auto& prop : props_) {
		prop.EmitTriangles(tris);
	}
	pod_.EmitTriangles(tris);
	gravels_.EmitTriangles(tris);
	fumes_.EmitTriangles(tris);

	pod_.EmitLights(scene);
}

} // namespace dg4
