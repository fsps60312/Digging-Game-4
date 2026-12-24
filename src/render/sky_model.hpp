#pragma once

#include "core/math.hpp"

#include <cstdint>
#include <vector>

namespace dg4 {

// Per-frame procedural sky / far-landscape / day-night state (zero OpenGL dependencies).
//
// The same state drives BOTH ray tracers:
//   - GPU: uploaded as plain uniforms to shaders/raytrace.comp (no SSBO ABI change)
//   - CPU: consumed by sky:: functions below inside CpuRaytracer (PNG self-verification)
//
// Analytic (triangle-free) environment layers, ordered near -> far:
//   1. Rear ground plane  y = surface_y,  ground_far_z < z < slab_back_z   (lit, shadowed, hazed)
//   2. Soil back wall     z = slab_back_z - 0.02, y < surface_y           (lit, shadowed; seen through caves)
//   3. 4 parallax hill / mountain silhouettes at real depths (ray-plane + 1D ridge height fields)
//   4. Sky dome: gradient, sun glow/disk, moon, stars, drifting fbm cloud deck
// When `enabled == false`, every function is inert and the renderers behave exactly as before.
struct SkyState {
	bool enabled = false;
	float time_of_day = 15.5f;   // hours [0, 24)

	Vec3f sun_dir{ -0.5f, 0.8f, 0.3f };  // normalized, may point below the horizon
	Vec3f sun_color{ 0.0f };             // direct radiance (0 at night)
	Vec3f sun_tint{ 1.0f, 0.9f, 0.7f };  // sky glow / disk tint
	Vec3f moon_dir{ 0.0f, 0.25f, -0.97f };
	Vec3f moon_color{ 0.0f };            // direct radiance (0 by day)

	Vec3f ambient{ 1.0f };               // ambient multiplier for surface-exposed points
	Vec3f zenith{ 0.16f, 0.40f, 0.85f };
	Vec3f horizon{ 0.62f, 0.78f, 0.95f };
	Vec3f cloud_color{ 1.0f };
	float night = 0.0f;                  // star / moon visibility [0, 1]
	float cloud_time = 0.0f;             // seconds of cloud drift

	// World geometry anchors (filled by World)
	float surface_y = -24.0f;            // top of the surface row / rear ground height
	float slab_back_z = -2.5f;           // back face of the 2.5D block slab
	float ground_far_z = -90.0f;         // rear ground ends where the nearest hill layer stands
	float seed = 0.0f;                   // landscape variation offset
	Vec3i soil_texture{ -1, -1, -1 };    // atlas info (w, h, offset) for the soil back wall

	// Cute 3D Celestial Sun (rendered far behind the alpine mountains; no SSBO ABI change)
	//   sun_sphere: (x, y, z, radius); w <= 0 hides the cute sun (night / disabled)
	//   sun_pose:   (head_yaw, head_pitch, head_roll, anim_time)
	//   sun_eyes:   (gaze_x, gaze_y, blink_l, blink_r); blink 0=open, (0..+1]=blink, [-1..0)=happy '^'
	//   sun_face:   (mouth_smile, mouth_o, brow_asym, blush_perk)
	Vec4f sun_sphere{ 707.0f, 484.0f, -2600.0f, 0.0f };
	Vec4f sun_pose{ 0.0f, 0.0f, 0.0f, 0.0f };
	Vec4f sun_eyes{ 0.0f, 0.0f, 0.0f, 0.0f };
	Vec4f sun_face{ 0.15f, 0.0f, 0.0f, 0.15f };

	// Distant 3D sky spectacle (rendered behind mountains at z=-1800..-1500, in front of the sun)
	//   sky_event_a: (x, y, z, progress); progress <= 0 hides event
	//   sky_event_b: (aux_x, aux_y, kind, seed); kind: 1=Rocket, 2=Fireworks, 3=Meteor
	Vec4f sky_event_a{ 0.0f, 0.0f, -1600.0f, 0.0f };
	Vec4f sky_event_b{ 0.0f, 1.0f, 0.0f, 0.0f };
};

enum class CuteSunMode : int {
	IdleSmile    = 0,
	CuriousTilt  = 1,
	PlayfulWink  = 2,
	HappySquint  = 3,
	LookAround   = 4,
	SurprisedOoh = 5,
	Wince        = 6, // '> <' squeezed eyes (crash wince / sunny cloud sneeze)
	Sleepy       = 7, // cozy half-lidded dawn/sunset yawn & doze
};

enum class SkyEventKind : int {
	None      = 0,
	Rocket    = 1,
	Fireworks = 2,
	Meteor    = 3,
};

struct SkyEventController {
	int kind = 0;
	float age = 0.0f;
	float duration = 0.0f;
	float cooldown = 10.0f;
	Vec3f start_pos{ 0.0f };
	Vec3f end_pos{ 0.0f };
	float drift_x = 0.0f;
	float seed = 0.0f;
	bool reaction_notified = false;
};

struct CuteSunInputs {
	Vec3f sun_pos{ 707.0f, 484.0f, -2600.0f };
	float surface_y = -24.0f;
	float time_of_day = 15.0f;
	Vec3f pod_pos{ 0.0f };
	Vec3f pod_vel{ 0.0f };
	bool pod_digging_surface = false;
	float pod_hard_impact = 0.0f;
	bool sky_event_active = false;
	int sky_event_kind = 0;
	float sky_event_progress = 0.0f;
	Vec3f sky_event_pos{ 0.0f };
	bool sky_event_just_happened = false;
};

struct CuteSunController {
	float anim_time = 0.0f;
	int mode = static_cast<int>(CuteSunMode::IdleSmile);
	float mode_timer = 3.2f;
	float blink_timer = 2.8f;
	float blink_phase = 0.0f;
	float react_cooldown = 0.0f;
	float tilt_sign = 1.0f;
	float look_x = 0.0f;
	float look_y = 0.0f;
	bool reacting_to_pod = false;

	// Natural delayed reaction queue (0.15..0.70 s notice delay before responding)
	bool has_pending = false;
	float pending_delay = 0.0f;
	int pending_mode = 0;
	float pending_duration = 2.4f;
	int pending_target_kind = 0; // 0=none/ambient, 1=pod, 2=sky event
	int target_kind = 0;         // active look-at target (kept synced with reacting_to_pod = target_kind==1)
	float reaction_elapsed = 0.0f;
	float underground_time = 0.0f;
	float prev_time_of_day = -1.0f;
	int active_event_kind = 0;

	// Smoothed live expression parameters
	float yaw = 0.0f;
	float pitch = 0.0f;
	float roll = 0.0f;
	float gaze_x = 0.0f;
	float gaze_y = 0.0f;
	float blink_l = 0.0f;
	float blink_r = 0.0f;
	float mouth_smile = 0.15f;
	float mouth_o = 0.0f;
	float brow_asym = 0.0f;
	float blush_perk = 0.15f;
};

namespace sky {

inline constexpr int kHitNone = 0;
inline constexpr int kHitGround = 1;
inline constexpr int kHitWall = 2;

// Fills the time-dependent fields (sun / moon / palette / night / sun_sphere) for `hours`.
void UpdateTimeOfDay(SkyState& s, float hours);

// Distant 3D sky spectacles (Rocket Launch, Fireworks, Meteor)
void TriggerSkyEvent(SkyEventController& ev, SkyEventKind kind, float surface_y, float sun_x, uint32_t& rng_state);
void UpdateSkyEvent(SkyEventController& ev, float dt, float surface_y, float sun_x, uint32_t& rng_state,
	bool& out_just_happened);
void SyncSkyEventToSky(const SkyEventController& ev, SkyState& s, Vec3f* out_target_pos = nullptr);

// Advances the cute sun's idle, delayed pod-reactive, sky-event, and ambient animations.
void UpdateCuteSun(CuteSunController& ctrl, float dt, const CuteSunInputs& in, uint32_t& rng_state);

// Copies current controller state onto SkyState uniforms/fields.
void SyncCuteSunToSky(const CuteSunController& ctrl, SkyState& s);

// Deterministically applies one of CuteSunMode (0..7) for tests & visual contact sheets.
void ApplyCuteSunPreset(SkyState& s, int preset_id);

// 0 at night .. 1 at full day (based on the sun's direct radiance).
float Daylight(const SkyState& s);

// 0 deep underground .. 1 at / above the surface.
float SurfaceFactor(const SkyState& s, float y);

// Ambient multiplier at height y (1.0 underground so mining visuals are untouched by time of day).
Vec3f AmbientScale(const SkyState& s, float y);

// Whether the sun / moon may light a point at height y (no sunlight below the surface line).
bool SunReaches(const SkyState& s, float y);

// Nearest analytic surface (rear ground / soil wall) closer than max_t.
bool IntersectAnalytic(const SkyState& s, const Vec3f& o, const Vec3f& d, float max_t, float& out_t, int& out_kind);

// True if the analytic soil (ground plane / back wall) blocks the segment o + d * [0, dist].
bool AnalyticOccludes(const SkyState& s, const Vec3f& o, const Vec3f& d, float dist);

Vec3f AnalyticNormal(int kind);

// Albedo of an analytic surface (soil wall samples the real Soil.png from `atlas`).
Vec3f AnalyticAlbedo(const SkyState& s, int kind, const Vec3f& p, const std::vector<Vec4f>& atlas);

// Aerial perspective toward the horizon haze color.
Vec3f ApplyAerialHaze(const SkyState& s, const Vec3f& col, float dist);

// Far landscape + sky seen along a ray that hit nothing nearer.
Vec3f Backdrop(const SkyState& s, const Vec3f& o, const Vec3f& d);

} // namespace sky
} // namespace dg4
