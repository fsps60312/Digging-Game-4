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
};

namespace sky {

inline constexpr int kHitNone = 0;
inline constexpr int kHitGround = 1;
inline constexpr int kHitWall = 2;

// Fills the time-dependent fields (sun / moon / palette / night) for `hours`, keeping geometry fields.
void UpdateTimeOfDay(SkyState& s, float hours);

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
