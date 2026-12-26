#include "world/world.hpp"

#include "core/constants.hpp"
#include "core/log.hpp"
#include "world/terrain/world_generator.hpp"

#include <algorithm>
#include <cfloat>
#include <cmath>

namespace dg4 {

namespace {

inline double StationCenterX(int32_t gx) {
	return (static_cast<double>(gx) + 0.5) * constants::kBlockWidth;
}

inline Mat4d DangerSignLeftTransform(double ground_y) {
	return Translate(Vec3d(StationCenterX(DiggingGame2WorldGenerator::kWorldMinX - 1), ground_y, -5.0)) *
		Rotate(Vec3d(0.0, 1.0, 0.0), 10.0 * constants::kDegToRad);
}

inline Mat4d DangerSignRightTransform(double ground_y) {
	return Translate(Vec3d(StationCenterX(DiggingGame2WorldGenerator::kWorldMaxX + 1), ground_y, -5.0)) *
		Rotate(Vec3d(0.0, 1.0, 0.0), -10.0 * constants::kDegToRad);
}

} // namespace

World::World(uint64_t rng_seed)
	: terrain_(Vec3d(0.0, 0.0, -constants::kBlockDepth * 0.5)),
	  pod_(PodStats{}),
	  world_seed_(rng_seed),
	  landscape_seed_(sky::CloudSeedFromWorldSeed(rng_seed)),
	  rng_(rng_seed) {
	terrain_.SetDefaultDiggingGame2Generator(rng_seed);
	const double ground_y = -4.0 * constants::kBlockHeight;
	traffic_cones_.SpawnDefaultBoundaryCones(ground_y);
	guard_rails_.SpawnDefaultBoundaryGuardRails(ground_y);
	terrain_.ClearStaticObstacles();
	for (const StaticBox2D& box : guard_rails_.BlockingObstacles2D()) {
		terrain_.AddStaticObstacle(box.min, box.max);
	}
}

void World::SetTimeOfDay(double hours) {
	time_of_day_ = std::fmod(hours, 24.0);
	if (time_of_day_ < 0.0) time_of_day_ += 24.0;
}

void World::AdvanceTimeOfDay(double delta_hours) {
	SetTimeOfDay(time_of_day_ + delta_hours);
}

void World::InitRenderResources(RenderScene& scene, const std::string& asset_dir) {
	terrain_.RegisterDefaultBlocks(&scene, asset_dir + "/textures/blocks");
	soil_texture_ = Vec3i(-1, -1, -1);
	const int32_t soil_mtl = terrain_.GetBlockDef(static_cast<uint16_t>(BlockType::Soil)).front_material_id;
	if (soil_mtl >= 0 && static_cast<size_t>(soil_mtl) < scene.Materials().size()) {
		soil_texture_ = scene.Materials()[static_cast<size_t>(soil_mtl)].diffuse_texture;
	}
	pod_.RegisterMaterials(scene);
	gravels_.RegisterMaterials(scene);
	fumes_.RegisterMaterials(scene);
	traffic_cones_.RegisterMaterials(scene);
	guard_rails_.RegisterMaterials(scene);

	// Load all 5 Digging Game 2 surface stations onto their exact Ground foundations:
	//   gx=-30: GasStation, gx=-15: OreProcessingZone, gx=0: MaintenancePlant,
	//   gx=+15: UpgradePlant, gx=+30: GroceryStore
	props_.clear();
	chimney_emitters_.clear();
	const double ground_y = -4.0 * constants::kBlockHeight; // top face of surface row gy = -5
	if (!asset_dir.empty()) {
		auto station_x = [](int32_t gx) { return (static_cast<double>(gx) + 0.5) * constants::kBlockWidth; };

		auto load_station = [&](const char* label, const std::string& rel_obj, const Mat4d& xform, bool load_mtl) -> bool {
			StaticProp prop;
			std::string err;
			if (prop.LoadFromObj(asset_dir + "/" + rel_obj, xform, 0, &err, &scene, load_mtl)) {
				DG4_LOG_INFO("WORLD", "Loaded ", label, " (", prop.TriangleCount(), " triangles)");
				props_.push_back(std::move(prop));
				return true;
			}
			DG4_LOG_WARN("WORLD", "Failed to load ", label, ": ", err);
			return false;
		};

		// 1. Gas Station (gx = -30, x = -177.0)
		load_station("GasStation", "models/gas_station/GasStation.obj",
			Translate(Vec3d(station_x(-30), ground_y, -1.5 * constants::kBlockDepth)) *
				Rotate(Vec3d(0.0, 1.0, 0.0), constants::kHalfPi),
			true);

		// 2. Ore Processing Zone (gx = -15, x = -87.0) + 3 stepped chimney smoke emitters
		{
			const Vec3d ore_origin(station_x(-15), ground_y, -10.5);
			if (load_station("OreProcessingZone", "models/ore_processing_zone/OreProcessingZone.obj",
				Translate(ore_origin), true)) {
				chimney_emitters_.push_back(ore_origin + Vec3d(-2.2, 14.3, -1.8));
				chimney_emitters_.push_back(ore_origin + Vec3d( 1.6, 16.1, -1.8));
				chimney_emitters_.push_back(ore_origin + Vec3d( 5.6, 17.9, -1.8));
			}
		}

		// 3. Maintenance Plant (gx = 0, x = +3.0, center of boulevard right behind spawn)
		load_station("MaintenancePlant", "models/maintenance_plant/MaintenancePlant.obj",
			Translate(Vec3d(station_x(0), ground_y, -10.5)), true);

		// 4. Upgrade Plant (gx = +15, x = +93.0)
		load_station("UpgradePlant", "models/upgrade_plant/UpgradePlant.obj",
			Translate(Vec3d(station_x(15), ground_y, -10.5)), true);

		// 5. Grocery Store (gx = +30, x = +183.0)
		load_station("GroceryStore", "models/grocery_store/GroceryStore.obj",
			Translate(Vec3d(station_x(30), ground_y, -10.5)), true);

		// 6. Boundary Danger Signs at both ends of the main map (gx = -51 / x = -303.0, gx = +50 / x = +303.0)
		load_station("DangerSign", "models/danger_sign/DangerSign.obj",
			DangerSignLeftTransform(ground_y), true);
		load_station("DangerSign", "models/danger_sign/DangerSign.obj",
			DangerSignRightTransform(ground_y), true);
	}

	// Build genuine 3D triangle mesh for rear meadow shelf, arbitrary-X terrain & recessed soil wall.
	far_landscape_.Init(scene, static_cast<float>(ground_y),
		static_cast<float>(-constants::kBlockDepth * 0.5), -36.0f, world_seed_, soil_texture_);
}

bool World::LoadStationFromMemory(int station_index, std::string_view obj_text, std::string_view mtl_text, RenderScene& scene) {
	const double ground_y = -4.0 * constants::kBlockHeight;
	auto station_x = [](int32_t gx) { return (static_cast<double>(gx) + 0.5) * constants::kBlockWidth; };
	const char* label = nullptr;
	Mat4d xform = Mat4d::Identity();
	Vec3d ore_origin(0.0);
	switch (station_index) {
	case 0:
		label = "GasStation";
		xform = Translate(Vec3d(station_x(-30), ground_y, -1.5 * constants::kBlockDepth)) *
			Rotate(Vec3d(0.0, 1.0, 0.0), constants::kHalfPi);
		break;
	case 1:
		label = "OreProcessingZone";
		ore_origin = Vec3d(station_x(-15), ground_y, -10.5);
		xform = Translate(ore_origin);
		break;
	case 2:
		label = "MaintenancePlant";
		xform = Translate(Vec3d(station_x(0), ground_y, -10.5));
		break;
	case 3:
		label = "UpgradePlant";
		xform = Translate(Vec3d(station_x(15), ground_y, -10.5));
		break;
	case 4:
		label = "GroceryStore";
		xform = Translate(Vec3d(station_x(30), ground_y, -10.5));
		break;
	case 5: {
		StaticProp left_sign;
		StaticProp right_sign;
		std::string err;
		if (!left_sign.LoadFromMemory("DangerSign", obj_text, mtl_text, DangerSignLeftTransform(ground_y), 0, &scene, true, &err) ||
		    !right_sign.LoadFromMemory("DangerSign", obj_text, mtl_text, DangerSignRightTransform(ground_y), 0, &scene, true, &err)) {
			return false;
		}
		props_.push_back(std::move(left_sign));
		props_.push_back(std::move(right_sign));
		return true;
	}
	default:
		return false;
	}
	StaticProp prop;
	std::string err;
	if (!prop.LoadFromMemory(label, obj_text, mtl_text, xform, 0, &scene, true, &err)) {
		return false;
	}
	if (station_index == 1) {
		chimney_emitters_.push_back(ore_origin + Vec3d(-2.2, 14.3, -1.8));
		chimney_emitters_.push_back(ore_origin + Vec3d( 1.6, 16.1, -1.8));
		chimney_emitters_.push_back(ore_origin + Vec3d( 5.6, 17.9, -1.8));
	}
	props_.push_back(std::move(prop));
	return true;
}

void World::ResetSimulation(uint64_t rng_seed) {
	world_seed_ = rng_seed;
	landscape_seed_ = sky::CloudSeedFromWorldSeed(rng_seed);
	rng_.Seed(rng_seed);
	terrain_.SetDefaultDiggingGame2Generator(rng_seed);
	far_landscape_.SetSeed(rng_seed);
	gravels_.Clear();
	fumes_.Clear();
	const double ground_y = -4.0 * constants::kBlockHeight;
	traffic_cones_.SpawnDefaultBoundaryCones(ground_y);
	guard_rails_.SpawnDefaultBoundaryGuardRails(ground_y);
	terrain_.ClearStaticObstacles();
	for (const StaticBox2D& box : guard_rails_.BlockingObstacles2D()) {
		terrain_.AddStaticObstacle(box.min, box.max);
	}
	chimney_fume_accum_ = 0.0;
	has_camera_pos_ = false;
	step_events_.Clear();
	last_frame_events_.Clear();
	pod_.Stats() = PodStats{};
	pod_.ResetPose(Vec3d(0.0, 0.0, 0.0));
}

void World::SetWorldSeed(uint64_t rng_seed) {
	world_seed_ = rng_seed;
	landscape_seed_ = sky::CloudSeedFromWorldSeed(rng_seed);
	terrain_.SetDefaultDiggingGame2Generator(rng_seed);
	far_landscape_.SetSeed(rng_seed);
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
		const double safe_dt = std::min(pod_.GetMaxSafeDt(remaining), traffic_cones_.GetMaxSafeDt(remaining));
		const double dt = std::min(remaining, std::max(safe_dt, 1e-6));

		// Phase 4: Integrate velocity -> integrate position & resolve contacts
		pod_.UpdateVelocity(dt, input);
		gravels_.UpdateVelocity(dt);

		step_events_.Clear();
		pod_.UpdatePosition(dt, input, terrain_, step_events_, rng_);
		gravels_.UpdatePosition(dt, cull_bounds);
		fumes_.UpdatePosition(dt);
		traffic_cones_.Step(dt, pod_, terrain_, guard_rails_.Colliders3D());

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

	// Advance animated day/night cycle, distant sky spectacles, and cute 3D sun reactions
	cloud_time_ += stats.simulated_seconds;
	if (!day_cycle_paused_) {
		AdvanceTimeOfDay(day_cycle_speed_ * stats.simulated_seconds);
	}
	{
		const float sim_dt = static_cast<float>(stats.simulated_seconds);
		const float surface_y = static_cast<float>(-4.0 * constants::kBlockHeight);
		const Vec3d sun_pos = sky::ComputeSunPositionD(surface_y, static_cast<float>(time_of_day_));
		bool surface_exciting = (pod_.DiggingCell().has_value() && pod_.DiggingCell()->y >= -6);
		for (const auto& ev : last_frame_events_.blocks_destroyed) {
			if (ev.cell.y >= -6) { surface_exciting = true; break; }
		}
		float peak_impact = 0.0f;
		const float inv_m = 1.0f / std::max(static_cast<float>(pod_.Stats().body_mass), 0.1f);
		for (const auto& imp : last_frame_events_.pod_impacts) {
			peak_impact = std::max(peak_impact, static_cast<float>(imp.impulse_magnitude) * inv_m);
		}
		bool ev_just_happened = false;
		if (sky_enabled_ && pod_.Body().position.y > surface_y - 12.0) {
			const float event_anchor_x = has_camera_pos_ ? static_cast<float>(last_camera_pos_.x) : static_cast<float>(pod_.Body().position.x);
			sky::UpdateSkyEvent(sky_event_, sim_dt, surface_y, static_cast<float>(sun_pos.x), cute_sun_rng_, ev_just_happened, event_anchor_x);
		}
		SkyState tmp_ev_sky;
		Vec3f ev_target(0.0f);
		sky::SyncSkyEventToSky(sky_event_, tmp_ev_sky, &ev_target);

		CuteSunInputs sun_in;
		sun_in.sun_pos = sun_pos;
		sun_in.cam_pos = Vec3f(last_camera_pos_);
		sun_in.has_cam_pos = has_camera_pos_;
		sun_in.surface_y = surface_y;
		sun_in.time_of_day = static_cast<float>(time_of_day_);
		sun_in.pod_pos = Vec3f(pod_.Body().position);
		sun_in.pod_vel = Vec3f(pod_.Body().velocity);
		sun_in.pod_digging_surface = surface_exciting;
		sun_in.pod_hard_impact = peak_impact;
		sun_in.sky_event_active = (sky_event_.kind != 0);
		sun_in.sky_event_kind = sky_event_.kind;
		sun_in.sky_event_progress = tmp_ev_sky.sky_event_a.w;
		sun_in.sky_event_pos = ev_target;
		sun_in.sky_event_just_happened = ev_just_happened;
		sky::UpdateCuteSun(cute_sun_, sim_dt, sun_in, cute_sun_rng_);
	}

	if (stats.substeps == 0) stats.min_dt = 0.0;
	return stats;
}

void World::ExtractRenderScene(RenderScene& scene, const CameraState& camera, int viewport_w, int viewport_h) {
	scene.BeginFrame();
	scene.Camera() = camera;
	last_camera_pos_ = camera.position;
	has_camera_pos_ = true;

	SkyState& sky = scene.Sky();
	sky.enabled = sky_enabled_;
	sky.surface_y = static_cast<float>(-4.0 * constants::kBlockHeight);
	sky.slab_back_z = static_cast<float>(-constants::kBlockDepth * 0.5);
	sky.ground_far_z = -36.0f;
	sky.seed = landscape_seed_;
	sky.terrain_seed = world_seed_;
	sky.cloud_time = static_cast<float>(cloud_time_);
	sky.soil_texture = soil_texture_;
	sky::UpdateTimeOfDay(sky, static_cast<float>(time_of_day_));
	sky::SyncCuteSunToSky(cute_sun_, sky);
	sky::SyncSkyEventToSky(sky_event_, sky);

	const XYBounds visible = WorldGrid::ComputeVisibleXYBounds(camera, viewport_w, viewport_h);
	auto& tris = scene.Triangles();

	terrain_.EmitVisibleTriangles(tris, visible);
	if (sky_enabled_) {
		far_landscape_.EmitVisible(scene, tris, visible, camera);
	}
	// Cull off-screen surface stations with margin so perspective depth / tall roofs never pop
	constexpr double kPropMargin = 20.0;
	for (const auto& prop : props_) {
		if (prop.OverlapsXY(visible.x_min - kPropMargin, visible.x_max + kPropMargin,
		                    visible.y_min - kPropMargin, visible.y_max + kPropMargin)) {
			prop.EmitTriangles(tris);
		}
	}
	pod_.EmitTriangles(tris);
	guard_rails_.EmitTriangles(tris, visible);
	traffic_cones_.EmitTriangles(tris, visible);
	gravels_.EmitTriangles(tris);
	fumes_.EmitTriangles(tris);

	// On the surface, sun/moon + headlights dominate; underground, keep full fill lights
	const float sf = sky::SurfaceFactor(sky, Vec3f(pod_.Body().position));
	const double fill_scale = sky.enabled ? (1.0 - 0.92 * static_cast<double>(sf)) : 1.0;
	pod_.EmitLights(scene, fill_scale);
}

} // namespace dg4
