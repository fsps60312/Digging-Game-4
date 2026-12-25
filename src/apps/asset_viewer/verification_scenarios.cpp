#include "apps/asset_viewer/verification_scenarios.hpp"

#include "core/constants.hpp"
#include "render/sky_model.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <random>

namespace dg4 {
namespace viewer {

namespace {

constexpr Vec2i kCaveCells[5] = {
	{ -1, -10 }, { 0, -10 }, { 1, -10 }, { 2, -10 }, { 1, -11 }
};

constexpr double kSurfaceY = -4.0 * constants::kBlockHeight; // -24.0

} // namespace

const std::vector<WorldScenarioPreset>& GetVerificationScenarios() {
	static const std::vector<WorldScenarioPreset> kScenarios = {
		// v0.5 — Sky, Stations & Underground
		{ "scene-dawn", "Dawn Surface Vista (06:40)", "v0.5 Sky/World",
		  "Rose-lavender dawn palette with surface stations & pod",
		  6.4, 3.0, -15.0, 42.0, -2.0, 60.0, false, false, -1, false, 0 },
		{ "scene-noon", "Noon Surface Vista (12:00)", "v0.5 Sky/World",
		  "Midday sky, overhead sunlight, clouds & meadow shelf",
		  12.0, 3.0, -15.0, 42.0, -2.0, 60.0, false, false, -1, false, 0 },
		{ "scene-afternoon", "Afternoon Surface Vista (15:00)", "v0.5 Sky/World",
		  "Warm afternoon vista matching default game spawn",
		  15.0, 3.0, -15.0, 42.0, -2.0, 60.0, false, false, -1, false, 0 },
		{ "scene-afternoon-wide", "Wide Stations Panorama (15:00)", "v0.5 Sky/World",
		  "Wide surface panorama framing all 5 DG2 stations",
		  15.0, 3.0, -10.0, 92.0, -6.0, 72.0, false, false, -1, false, 0 },
		{ "scene-sunset-ore", "Sunset Over Ore Zone (18:00)", "v0.5 Sky/World",
		  "Amber sunset behind OreProcessingZone chimneys & 3D smoke",
		  18.0, -87.0, -15.0, 44.0, -2.0, 60.0, false, false, -1, false, 0 },
		{ "scene-night", "Night Vista & Headlights (23:00)", "v0.5 Sky/World",
		  "Starry night, full moon & directional pod headlights",
		  23.0, 3.0, -15.0, 42.0, -2.0, 60.0, false, false, -1, false, 0 },
		{ "scene-underground", "Underground Cave & Soil Wall", "v0.5 Sky/World",
		  "Dug pocket exposing recessed soil back wall & headlight shadows",
		  15.0, 3.0, -55.5, 34.0, -2.5, 60.0, true, false, -1, false, 0, false },

		// v0.6 — Cute 3D Sun & Distant Sky Spectacles
		{ "scene-sun-closeup", "Cute Sun Close-Up (Expressions)", "v0.6 Cute Sun",
		  "Telephoto 1 AU close-up; press F2 to cycle 8 expressions",
		  15.0, 3.0, -15.0, 42.0, -2.0, 13.0, false, true, 0, false, 0, false },
		{ "scene-sun-react", "Cute Sun Pod-Reactive (15:00)", "v0.6 Cute Sun",
		  "Sun rotated toward pod via double-precision dir(pod - sun)",
		  15.0, 3.0, -15.0, 42.0, -2.0, 60.0, false, false, -1, true, 0 },
		{ "scene-sky-rocket", "Sky Spectacle: Rocket (15:00)", "v0.6 Cute Sun",
		  "Distant rocket launch plume with delayed sun tracking",
		  15.0, 3.0, -15.0, 42.0, -2.0, 60.0, false, false, -1, false, 1 },
		{ "scene-sky-fireworks", "Sky Spectacle: Fireworks (15:00)", "v0.6 Cute Sun",
		  "Distant 16-arm fireworks bloom with delayed sun awe",
		  15.0, 3.0, -15.0, 42.0, -2.0, 60.0, false, false, -1, false, 2 },
		{ "scene-sky-meteor", "Sky Spectacle: Meteor (15:00)", "v0.6 Cute Sun",
		  "Distant streaking meteor trail with smooth falloff",
		  15.0, 3.0, -15.0, 42.0, -2.0, 60.0, false, false, -1, false, 3 },

		// v0.7 — Real 3D Terrain & 6,371 km Curved Ocean Horizon
		{ "scene-sunrise-horizon", "Sunrise on Curved Ocean (06:00)", "v0.7 Curved Ocean",
		  "1 AU sun rising across the 6,371 km ocean horizon bay",
		  6.0, 3.0, -15.0, 42.0, -2.0, 60.0, false, false, -1, false, 0 },
		{ "scene-sunset-horizon", "Sunset on Curved Ocean (18:00)", "v0.7 Curved Ocean",
		  "1 AU sun setting across the 6,371 km ocean horizon bay",
		  18.0, 3.0, -15.0, 42.0, -2.0, 60.0, false, false, -1, false, 0 },
		{ "scene-aerial-sunset", "Aerial Curved Ocean Sunset (18:00)", "v0.7 Curved Ocean",
		  "High-altitude vista of bays, surf foam & sunset glitter",
		  18.0, 3.0, 95.0, 42.0, -14.0, 72.0, false, false, -1, false, 0 },
		{ "scene-aerial-noon", "Aerial Curved Ocean Noon (12:00)", "v0.7 Curved Ocean",
		  "High-altitude turquoise bays & noon sun specular path",
		  12.0, 3.0, 95.0, 42.0, -14.0, 72.0, false, false, -1, false, 0 },
		{ "scene-aerial-midnight", "Aerial Curved Ocean Midnight (00:00)", "v0.7 Curved Ocean",
		  "Midnight sun occluded beneath horizon; moonlit ocean glitter",
		  0.0, 3.0, 140.0, 42.0, -22.0, 72.0, false, false, -1, false, 0 },

		// v0.8 — Native Arbitrary-X Non-Repeating Terrain
		{ "scene-far-x-aerial", "Far-X Aerial Terrain (x = +120,000)", "v0.8 Arbitrary-X",
		  "High-altitude view far east proving zero wrap & crisp precision",
		  15.0, 120000.0, 95.0, 42.0, -14.0, 72.0, false, false, -1, false, 0, true },
		{ "scene-far-x-negative", "Far-X Negative Coast (x = -85,000)", "v0.8 Arbitrary-X",
		  "Sunset coast far west proving negative-X hash symmetry & variety",
		  17.6, -85000.0, 75.0, 42.0, -10.0, 68.0, false, false, -1, false, 0, true },
	};
	return kScenarios;
}

const char* SunExprName(int expr) {
	static constexpr const char* kNames[9] = {
		"Auto", "Idle", "Curious", "Wink", "Happy", "Look", "Ooh", "Wince", "Sleepy"
	};
	if (expr < 0 || expr > 7) return kNames[0];
	return kNames[expr + 1];
}

const char* SkyEventName(int ev) {
	switch (ev) {
	case 1: return "Rocket";
	case 2: return "Fireworks";
	case 3: return "Meteor";
	default: return "None";
	}
}

std::string FormatTimeHours(double hours) {
	double h = std::fmod(hours, 24.0);
	if (h < 0.0) h += 24.0;
	const int total_mins = static_cast<int>(h * 60.0 + 0.5) % (24 * 60);
	const int hh = total_mins / 60;
	const int mm = total_mins % 60;
	char buf[16];
	std::snprintf(buf, sizeof(buf), "%02d:%02d", hh, mm);
	return std::string(buf);
}

void WorldScenarioSession::EnsureInitialized(RenderScene& scene, const std::string& assets_dir) {
	if (initialized_ && loaded_assets_dir_ == assets_dir) return;
	world_ = std::make_unique<World>(world_seed_);
	world_->InitRenderResources(scene, assets_dir);
	world_->SetDayCycleSpeed(24.0 / 120.0); // pleasant 2-minute full day cycle when Space=PLAY
	world_->SetDayCyclePaused(true);
	world_->PlayerPod().SetLivery(scene, livery_);
	surface_y_ = kSurfaceY;
	loaded_assets_dir_ = assets_dir;
	initialized_ = true;
	surface_smoke_warmed_ = false;
	cave_carved_ = false;
}

void WorldScenarioSession::RestoreCaveCells() {
	if (!world_ || !cave_carved_) return;
	for (size_t i = 0; i < 5; ++i) {
		world_->Terrain().SetBlock(kCaveCells[i], saved_cave_blocks_[i]);
	}
	cave_carved_ = false;
}

void WorldScenarioSession::CarveCaveCells() {
	if (!world_ || cave_carved_) return;
	for (size_t i = 0; i < 5; ++i) {
		const BlockCell* cell = world_->Terrain().GetCell(kCaveCells[i]);
		saved_cave_blocks_[i] = cell ? cell->type : 0;
		world_->Terrain().SetBlock(kCaveCells[i], 0);
	}
	cave_carved_ = true;
}

void WorldScenarioSession::StepSunAndEvent(float dt, bool pod_digging_trigger, bool ev_just_happened) {
	if (!world_) return;
	const float hours = static_cast<float>(world_->TimeOfDay());
	const Vec3d sp = sky::ComputeSunPositionD(static_cast<float>(surface_y_), hours);
	const Vec3f pp(world_->PlayerPod().Body().position);

	SkyState tmp_sky;
	tmp_sky.surface_y = static_cast<float>(surface_y_);
	sky::UpdateTimeOfDay(tmp_sky, hours);

	bool fired = ev_just_happened;
	if (world_->SkyEvent().kind != 0) {
		bool ev_fire = false;
		sky::UpdateSkyEvent(world_->SkyEvent(), dt, static_cast<float>(surface_y_),
			tmp_sky.sun_sphere.x, scenario_rng_, ev_fire, static_cast<float>(world_->LastCameraPos().x));
		if (ev_fire) fired = true;
	}
	Vec3f target_p(0.0f);
	sky::SyncSkyEventToSky(world_->SkyEvent(), tmp_sky, &target_p);

	CuteSunInputs in;
	in.sun_pos = sp;
	in.cam_pos = Vec3f(world_->LastCameraPos());
	in.has_cam_pos = true;
	in.surface_y = static_cast<float>(surface_y_);
	in.time_of_day = hours;
	in.pod_pos = pp;
	in.pod_vel = Vec3f(world_->PlayerPod().Body().velocity);
	in.pod_digging_surface = pod_digging_trigger;
	in.sky_event_active = (world_->SkyEvent().kind != 0);
	in.sky_event_kind = world_->SkyEvent().kind;
	in.sky_event_progress = tmp_sky.sky_event_a.w;
	in.sky_event_pos = target_p;
	in.sky_event_just_happened = fired;
	sky::UpdateCuteSun(world_->CuteSun(), dt, in, scenario_rng_);
}

void WorldScenarioSession::LoadPreset(const WorldScenarioPreset& preset, RenderScene& scene,
	const std::string& assets_dir, CameraState& out_cam) {
	EnsureInitialized(scene, assets_dir);

	live_play_ = false;
	sun_anim_active_ = false;
	active_supports_terrain_seed_ = preset.supports_terrain_seed;
	sun_expr_override_ = preset.sun_expr;
	scenario_rng_ = 0x2468ACE1u;

	world_->SetDayCyclePaused(true);
	world_->SetTimeOfDay(preset.time_of_day);
	world_->CuteSun() = CuteSunController{};
	world_->SkyEvent() = SkyEventController{};

	if (preset.underground) {
		CarveCaveCells();
		const Vec3d pod_pos(3.0, -9.5 * constants::kBlockHeight, 0.0);
		world_->PlayerPod().ResetPose(pod_pos);
		out_cam.position = Vec3d(3.0, pod_pos.y + 1.5, 34.0);
		const Vec3d look_target(3.0, pod_pos.y - 1.0, 0.0);
		out_cam.direction = SafeNormalize(look_target - out_cam.position, Vec3d(0.0, 0.0, -1.0));
		out_cam.up = Vec3d(0.0, 1.0, 0.0);
		out_cam.fov = Clamp(preset.fov_deg, 10.0, 105.0) * constants::kDegToRad;
		return;
	}

	RestoreCaveCells();
	world_->PlayerPod().ResetPose(Vec3d(preset.cam_x - 8.0, surface_y_ + 2.6, 0.0));

	if (!surface_smoke_warmed_) {
		// Step 45 idle ticks once so OreProcessingZone chimneys emit 3D smoke puffs immediately
		const XYBounds sim_bounds{ preset.cam_x - 160.0, preset.cam_x + 160.0, -120.0, 80.0 };
		PodControlInput idle{};
		for (int i = 0; i < 45; ++i) {
			world_->Advance(1.0 / 30.0, idle, sim_bounds);
		}
		// Reset sun/event controllers after warm-up so preset state is deterministic
		world_->CuteSun() = CuteSunController{};
		world_->SkyEvent() = SkyEventController{};
		surface_smoke_warmed_ = true;
	}

	world_->SetLastCameraPos(Vec3d(preset.cam_x, preset.cam_y, preset.cam_z));
	if (preset.sky_event > 0) {
		SkyState tmp_sky;
		tmp_sky.surface_y = static_cast<float>(surface_y_);
		sky::UpdateTimeOfDay(tmp_sky, static_cast<float>(preset.time_of_day));
		sky::TriggerSkyEvent(world_->SkyEvent(), static_cast<SkyEventKind>(preset.sky_event),
			static_cast<float>(surface_y_), tmp_sky.sun_sphere.x, scenario_rng_, static_cast<float>(preset.cam_x));
		const float target_u = (preset.sky_event == 1) ? 0.56f : ((preset.sky_event == 2) ? 0.58f : 0.48f);
		const float total_t = world_->SkyEvent().duration * target_u;
		const int steps = std::max(1, static_cast<int>(total_t * 30.0f));
		const float step_dt = total_t / static_cast<float>(steps);
		for (int i = 0; i < steps; ++i) {
			StepSunAndEvent(step_dt, false, false);
		}
	} else if (preset.sun_react) {
		scenario_rng_ = 0x12345678u;
		for (int i = 0; i < 45; ++i) {
			StepSunAndEvent(1.0f / 30.0f, i == 0, false);
		}
	}

	out_cam.position = Vec3d(preset.cam_x, preset.cam_y, preset.cam_z);
	out_cam.up = Vec3d(0.0, 1.0, 0.0);
	if (preset.aim_at_sun) {
		out_cam.direction = SafeNormalize(
			Vec3d(sky::ComputeSunDirection(static_cast<float>(preset.time_of_day))),
			Vec3d(0.0, 0.0, -1.0));
		out_cam.fov = Clamp(preset.fov_deg, 10.0, 105.0) * constants::kDegToRad;
	} else {
		const Vec3d look_target(preset.cam_x, preset.cam_y + preset.look_y_offset, 0.0);
		out_cam.direction = SafeNormalize(look_target - out_cam.position, Vec3d(0.0, 0.0, -1.0));
		out_cam.fov = Clamp(preset.fov_deg, 10.0, 105.0) * constants::kDegToRad;
	}
}

void WorldScenarioSession::SetLivePlay(bool live) {
	live_play_ = live;
	if (world_) world_->SetDayCyclePaused(!live);
}

void WorldScenarioSession::SetTimeOfDay(double hours) {
	if (world_) world_->SetTimeOfDay(hours);
}

void WorldScenarioSession::ScrubTime(double delta_hours) {
	if (world_) world_->AdvanceTimeOfDay(delta_hours);
}

int WorldScenarioSession::CycleSunExpression() {
	if (sun_expr_override_ < 0) sun_expr_override_ = 0;
	else if (sun_expr_override_ >= 7) sun_expr_override_ = -1;
	else ++sun_expr_override_;
	return sun_expr_override_;
}

void WorldScenarioSession::TriggerSunReact() {
	if (!world_) return;
	sun_expr_override_ = -1;
	sun_anim_active_ = true;
	StepSunAndEvent(1.0f / 30.0f, true, false);
}

int WorldScenarioSession::CycleSkyEvent() {
	if (!world_) return 0;
	const int cur = world_->SkyEvent().kind;
	const int next = (cur + 1) % 4; // None(0)->Rocket(1)->Fireworks(2)->Meteor(3)->None(0)
	if (next == 0) {
		world_->SkyEvent() = SkyEventController{};
		return 0;
	}
	SkyState tmp_sky;
	tmp_sky.surface_y = static_cast<float>(surface_y_);
	sky::UpdateTimeOfDay(tmp_sky, static_cast<float>(world_->TimeOfDay()));
	sun_expr_override_ = -1;
	sun_anim_active_ = true;
	sky::TriggerSkyEvent(world_->SkyEvent(), static_cast<SkyEventKind>(next),
		static_cast<float>(surface_y_), tmp_sky.sun_sphere.x, scenario_rng_, static_cast<float>(world_->LastCameraPos().x));
	return next;
}

void WorldScenarioSession::SetPodLivery(RenderScene& scene, PodLivery livery) {
	livery_ = livery;
	if (world_) world_->PlayerPod().SetLivery(scene, livery);
}

void WorldScenarioSession::SetWorldSeed(uint64_t seed) {
	world_seed_ = seed;
	if (!world_) return;
	world_->SetWorldSeed(seed);
	if (cave_carved_) {
		// World::SetWorldSeed regenerates underground chunks; preserve carved cave pocket.
		cave_carved_ = false;
		CarveCaveCells();
	}
}

uint64_t WorldScenarioSession::RandomizeTerrainSeed() {
	if (seed_rng_state_ == 0) {
		std::random_device rd;
		const uint64_t r0 = static_cast<uint64_t>(rd());
		const uint64_t r1 = static_cast<uint64_t>(rd());
		const uint64_t tick = static_cast<uint64_t>(
			std::chrono::steady_clock::now().time_since_epoch().count());
		seed_rng_state_ = ((r0 << 32) | r1) ^ tick ^ 0x9E3779B97F4A7C15ULL;
	}
	// SplitMix64 step for well-distributed non-repeating 64-bit seeds.
	seed_rng_state_ += 0x9E3779B97F4A7C15ULL;
	uint64_t z = seed_rng_state_;
	z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ULL;
	z = (z ^ (z >> 27)) * 0x94D049BB133111EBULL;
	const uint64_t next_seed = z ^ (z >> 31);
	SetWorldSeed(next_seed);
	return next_seed;
}

void WorldScenarioSession::ResetTerrainSeed() {
	SetWorldSeed(sky::kDefaultTerrainSeed);
}

std::string WorldScenarioSession::FormatSeedHex() const {
	char buf[24];
	std::snprintf(buf, sizeof(buf), "0x%016llX", static_cast<unsigned long long>(world_seed_));
	return std::string(buf);
}

void WorldScenarioSession::Update(double dt, const CameraState& cam) {
	if (!world_) return;
	const double step = std::clamp(dt, 0.0, 0.05);
	if (live_play_) {
		const XYBounds sim_bounds{ cam.position.x - 160.0, cam.position.x + 160.0, -120.0, 80.0 };
		PodControlInput idle{};
		world_->Advance(step, idle, sim_bounds);
	} else if (sun_anim_active_ || world_->SkyEvent().kind != 0) {
		StepSunAndEvent(static_cast<float>(step), false, false);
		if (world_->SkyEvent().kind == 0 && !world_->CuteSun().has_pending && !world_->CuteSun().reacting_to_pod) {
			sun_anim_active_ = false;
		}
	}
}

void WorldScenarioSession::ExtractFrame(RenderScene& scene, const CameraState& cam, int viewport_w, int viewport_h) {
	if (!world_) return;
	world_->ExtractRenderScene(scene, cam, viewport_w, viewport_h);
	if (sun_expr_override_ >= 0) {
		sky::ApplyCuteSunPreset(scene.Sky(), sun_expr_override_);
	}
}

} // namespace viewer
} // namespace dg4
