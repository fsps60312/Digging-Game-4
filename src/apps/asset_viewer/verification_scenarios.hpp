#pragma once

#include "render/render_scene.hpp"
#include "world/pod/pod_livery.hpp"
#include "world/world.hpp"

#include <array>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace dg4 {
namespace viewer {

struct WorldScenarioPreset {
	const char* slug = "";
	const char* name = "";
	const char* group = "";
	const char* description = "";
	double time_of_day = 15.0;
	double cam_x = 3.0;
	double cam_y = -15.0;
	double cam_z = 42.0;
	double look_y_offset = -2.0;
	double fov_deg = 60.0;
	bool underground = false;
	bool aim_at_sun = false;
	int sun_expr = -1;   // -1 = live/auto, 0..7 = CuteSunMode preset
	bool sun_react = false;
	int sky_event = 0;   // 0=none, 1=Rocket, 2=Fireworks, 3=Meteor
	bool supports_terrain_seed = true;
};

const std::vector<WorldScenarioPreset>& GetVerificationScenarios();

const char* SunExprName(int expr);
const char* SkyEventName(int ev);
std::string FormatTimeHours(double hours);

// Reusable headless World session for browsing, verifying, and rendering past & current
// visual verification scenarios inside asset_viewer (zero GL / window dependencies).
class WorldScenarioSession {
public:
	void EnsureInitialized(RenderScene& scene, const std::string& assets_dir);

	void LoadPreset(const WorldScenarioPreset& preset, RenderScene& scene,
		const std::string& assets_dir, CameraState& out_cam);

	void SetLivePlay(bool live);
	bool IsLivePlay() const { return live_play_; }
	void ToggleLivePlay() { SetLivePlay(!live_play_); }

	void SetTimeOfDay(double hours);
	double TimeOfDay() const { return world_ ? world_->TimeOfDay() : 15.0; }
	void ScrubTime(double delta_hours);

	void SetSunExpression(int expr) { sun_expr_override_ = expr; }
	int SunExpression() const { return sun_expr_override_; }
	int CycleSunExpression();

	void TriggerSunReact();
	int CycleSkyEvent();
	int CurrentSkyEvent() const { return world_ ? world_->SkyEvent().kind : 0; }

	void SetPodLivery(RenderScene& scene, PodLivery livery);
	PodLivery CurrentPodLivery() const { return livery_; }

	void SetWorldSeed(uint64_t seed);
	uint64_t RandomizeTerrainSeed();
	void ResetTerrainSeed();
	uint64_t WorldSeed() const { return world_seed_; }
	bool SupportsTerrainSeed() const { return active_supports_terrain_seed_; }
	std::string FormatSeedHex() const;

	void Update(double dt, const CameraState& cam);
	void ExtractFrame(RenderScene& scene, const CameraState& cam, int viewport_w, int viewport_h);

	bool HasActivePreset() const { return world_ != nullptr; }

private:
	void RestoreCaveCells();
	void CarveCaveCells();
	void StepSunAndEvent(float dt, bool pod_digging_trigger, bool ev_just_happened);

	std::unique_ptr<World> world_;
	std::string loaded_assets_dir_;
	bool initialized_ = false;
	bool surface_smoke_warmed_ = false;
	bool cave_carved_ = false;
	std::array<uint16_t, 5> saved_cave_blocks_{};

	bool live_play_ = false;
	bool sun_anim_active_ = false;
	bool active_supports_terrain_seed_ = true;
	int sun_expr_override_ = -1;
	uint32_t scenario_rng_ = 0x2468ACE1u;
	uint64_t world_seed_ = sky::kDefaultTerrainSeed;
	uint64_t seed_rng_state_ = 0;
	PodLivery livery_ = PodLivery::DeepEarthAmber;
	double surface_y_ = -24.0;
};

} // namespace viewer
} // namespace dg4
