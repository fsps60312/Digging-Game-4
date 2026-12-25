#pragma once

#include "core/math.hpp"

#include <cstdint>
#include <vector>

namespace dg4 {

// Per-frame procedural sky / real 3D terrain / curved-ocean horizon / day-night state (zero GL deps).
//
// The same state drives ALL four renderers:
//   - CPU:     sky:: functions below inside CpuRaytracer (PNG self-verification)
//   - OpenGL:  shaders/raytrace.comp
//   - WebGL 2: web/src/05-renderer-webgl2.js
//   - WebGPU:  web/src/06-renderer-webgpu.js
//
// Analytic (triangle-free) environment layers, ordered near -> far:
//   1. Rear meadow shelf    y = surface_y,  ground_far_z < z < slab_back_z (flat, shadowed, hazed)
//   2. Soil back wall       z = slab_back_z - 0.02, y < surface_y          (recessed cave backdrop)
//   3. Real 3D terrain      continuous heightfield h(x, z), z in [kOceanCurveZ, ground_far_z]
//   4. Curved ocean         flat coastal bay water + C1-tangent 180-deg back half-cylinder (>90 deg)
//                           bending downward at z <= kOceanCurveZ so the far edge & underside are
//                           never visible from any altitude
//   5. Sky dome             gradient, constant-radius Cute 3D Sun orbiting BEHIND the curved ocean
//                           (physical horizon sunrise/sunset — never shrinks/enlarges), sky events,
//                           stars, moon, drifting fbm cloud deck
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
	float cloud_time = 0.0f;             // seconds of cloud/wave drift

	// World geometry anchors (filled by World)
	float surface_y = -24.0f;            // top of the surface row / flat station shelf height
	float slab_back_z = -2.5f;           // back face of the 2.5D block slab
	float ground_far_z = -36.0f;         // flat shelf ends where the real 3D terrain begins
	float seed = 42.17f;                 // float32-safe cloud/sky drift seed derived from terrain_seed
	uint64_t terrain_seed = 0x20261223CAFEBABEULL; // save-ready 64-bit world seed for arbitrary-X terrain
	Vec3i soil_texture{ -1, -1, -1 };    // atlas info (w, h, offset) for the soil back wall

	// Cute 3D Celestial Sun (real 1 AU concentric orbit behind the 6,371 km ocean cylinder).
	//   sun_sphere: normalized GPU coordinates (C_gpu = (P_sun - (0, sea_y, 0)) * (100 / R_sun), w = 100)
	//               so float32 shaders stay 100% precision-safe at 1 AU with constant apparent size!
	//   sun_pose:   (head_yaw, head_pitch, head_roll, anim_time)
	//   sun_eyes:   (gaze_x, gaze_y, blink_l, blink_r); blink 0=open, (0..+1]=blink, [-1..0)=happy '^'
	//   sun_face:   (mouth_smile, mouth_o, brow_asym, blush_perk)
	Vec4f sun_sphere{ 536.0f, 423.0f, -1970.0f, 100.0f };
	Vec4f sun_pose{ 0.0f, 0.0f, 0.0f, 0.0f };
	Vec4f sun_eyes{ 0.0f, 0.0f, 0.0f, 0.0f };
	Vec4f sun_face{ 0.15f, 0.0f, 0.0f, 0.15f };

	// Distant 3D sky spectacle (rendered behind mountains, in front of the sun)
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
	Vec3d sun_pos{ 38450000000.0, 30370000000.0, -141380000000.0 };
	Vec3f cam_pos{ 0.0f, 0.0f, 47.434f };
	bool has_cam_pos = false;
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

// Real planetary scale constants (1 world unit = 1 meter):
//   - Ocean is a horizontal Earth-radius cylinder (R_earth = 6,371 km) along X, keeping far land
//     and horizon dip physically consistent for all horizontal world coordinates x in (-inf, +inf).
//   - No analytic ground/wall or raymarched terrain: FarLandscapeMesh emits genuine 3D triangles.
//   - Only the 6,371 km curved ocean cylinder + 1 AU Cute Sun / sky dome live in the miss shader.
inline constexpr uint64_t kDefaultTerrainSeed   = 0x20261223CAFEBABEULL;
inline constexpr float    kFixedTerrainSeed     = 42.17f;
inline constexpr float    kSeaLevelOffset       = -4.0f;
inline constexpr float  kTerrainFarZ          = -1550.0f;
inline constexpr float  kOceanCylinderRadius  = 6371000.0f;
inline constexpr double kSunAltitudeMeters    = 149600000000.0;
inline constexpr double kSunOrbitRadiusMeters = static_cast<double>(kOceanCylinderRadius) + kSunAltitudeMeters;
inline constexpr double kSunOrbitHalfAngleDeg = 14.5;
inline constexpr double kSunAngularRadiusRad  = 2.75 * 3.14159265358979323846 / 180.0;
inline constexpr double kSunRadiusMeters      = 7177528027.0; // kSunAltitudeMeters * sin(2.75 deg)
inline constexpr float  kSunGpuRadius         = 100.0f;       // normalized GPU radius unit (float32-safe)
inline constexpr float  kSunOrbitInGpuUnits   = 2084.372f;    // (kSunOrbitRadiusMeters / kSunRadiusMeters) * 100

// Screen-consistent virtual sun distance for expressive head tracking (keeps exact screen position).
inline constexpr double kSunLookMinDistMeters = 110.0;
inline constexpr double kSunLookDistScale     = 2.2;
inline constexpr float  kSunLookMaxYawRad     = 0.72f;  // ~41 deg
inline constexpr float  kSunLookMinPitchRad   = -0.56f; // ~-32 deg
inline constexpr float  kSunLookMaxPitchRad   = 0.46f;  // ~+26 deg

// Exact unit direction along the symmetric 1:1 circle bent parallel on the ocean cylinder (-14.5..+14.5 deg).
Vec3f ComputeSunDirection(float hours);

// Virtual sun position along the camera-to-sun ray scaled to target distance for visible head tracking.
Vec3d ComputeVirtualSunPosition(const Vec3d& sun_pos_1au, const Vec3d& cam_pos, const Vec3d& target_pos);

// Exact double-precision sun center in real meters (1 AU from the ocean cylinder surface).
Vec3d ComputeSunPositionD(float surface_y, float hours);

// Convenience float wrapper (prefer ComputeSunPositionD for exact direction math at 1 AU).
Vec3f ComputeSunPosition(float surface_y, float hours);

// Maps a 64-bit world seed to a float32-safe sky/cloud drift seed in [0, 1024).
float CloudSeedFromWorldSeed(uint64_t world_seed);

// Deterministic arbitrary-X, non-repeating 3D background terrain heightfield h(x, z).
float TerrainHeight(const SkyState& s, double x, double z);

// Analytically-cancelled intersection with the horizontal Earth-radius cylindrical ocean.
bool IntersectCurvedOcean(const SkyState& s, const Vec3f& o, const Vec3f& d, float max_t, float& out_t, bool& out_curved);

// Fills the time-dependent fields (sun / moon / palette / night / constant-radius sun_sphere).
void UpdateTimeOfDay(SkyState& s, float hours);

// Distant 3D sky spectacles (Rocket Launch, Fireworks, Meteor)
void TriggerSkyEvent(SkyEventController& ev, SkyEventKind kind, float surface_y, float sun_x, uint32_t& rng_state,
	float anchor_x = 0.0f);
void UpdateSkyEvent(SkyEventController& ev, float dt, float surface_y, float sun_x, uint32_t& rng_state,
	bool& out_just_happened, float anchor_x = 0.0f);
void SyncSkyEventToSky(const SkyEventController& ev, SkyState& s, Vec3f* out_target_pos = nullptr);

// Advances the cute sun's idle, delayed pod-reactive, sky-event, and ambient animations.
void UpdateCuteSun(CuteSunController& ctrl, float dt, const CuteSunInputs& in, uint32_t& rng_state);

// Copies current controller state onto SkyState uniforms/fields.
void SyncCuteSunToSky(const CuteSunController& ctrl, SkyState& s);

// Deterministically applies one of CuteSunMode (0..7) for tests & visual contact sheets.
void ApplyCuteSunPreset(SkyState& s, int preset_id);

// 0 at night .. 1 at full day (based on the sun's direct radiance).
float Daylight(const SkyState& s);

// 0 deep underground .. 1 at / above the surface (anything behind slab_back_z - 0.5 is outdoors).
float SurfaceFactor(const SkyState& s, const Vec3f& p);

// Ambient multiplier at point p (1.0 underground so mining visuals are untouched by time of day).
Vec3f AmbientScale(const SkyState& s, const Vec3f& p);

// Whether the sun / moon may light point p (outdoors above surface_y or behind the 2.5D slab).
bool SunReaches(const SkyState& s, const Vec3f& p);

// Aerial perspective toward the horizon haze color.
Vec3f ApplyAerialHaze(const SkyState& s, const Vec3f& col, float dist);

// Curved ocean horizon + sky seen along a ray that hit no 3D triangle.
Vec3f Backdrop(const SkyState& s, const Vec3f& o, const Vec3f& d);

} // namespace sky
} // namespace dg4
