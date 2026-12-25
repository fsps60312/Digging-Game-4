#include "render/sky_model.hpp"

#include <algorithm>
#include <cfloat>
#include <cmath>

// NOTE: Every function in the anonymous namespace below is mirrored line-for-line in
// shaders/raytrace.comp ("Procedural Sky & Far Landscape" section). Keep both in sync so the
// headless CPU PNG renders (asset_viewer --world-png) match what the game shows on the GPU.

namespace dg4 {
namespace sky {
namespace {

// ---------- GLSL-style helpers ----------
inline float Fract(float x) { return x - std::floor(x); }
inline float Mix(float a, float b, float t) { return a + (b - a) * t; }
inline Vec3f Mix(const Vec3f& a, const Vec3f& b, float t) { return a + (b - a) * t; }
inline float Saturate(float x) { return std::clamp(x, 0.0f, 1.0f); }
inline float SmoothStep(float e0, float e1, float x) {
	const float t = Saturate((x - e0) / (e1 - e0));
	return t * t * (3.0f - 2.0f * t);
}

// ---------- Integer hash + value noise (bit-identical uint math in GLSL) ----------
inline uint32_t Pcg(uint32_t v) {
	const uint32_t state = v * 747796405u + 2891336453u;
	const uint32_t word = ((state >> ((state >> 28u) + 4u)) ^ state) * 277803737u;
	return (word >> 22u) ^ word;
}
inline float Hash1(int32_t i) {
	return static_cast<float>(Pcg(static_cast<uint32_t>(i))) * (1.0f / 4294967296.0f);
}
inline float Hash2(int32_t x, int32_t y) {
	return static_cast<float>(Pcg(static_cast<uint32_t>(x) ^ Pcg(static_cast<uint32_t>(y) + 0x9E3779B9u))) *
		(1.0f / 4294967296.0f);
}
inline float Hash3(int32_t x, int32_t y, int32_t z) {
	return static_cast<float>(Pcg(static_cast<uint32_t>(x) ^ Pcg(static_cast<uint32_t>(y) ^ Pcg(static_cast<uint32_t>(z))))) *
		(1.0f / 4294967296.0f);
}

float Noise1(float x) {
	const float i = std::floor(x);
	const float f = x - i;
	const float u = f * f * (3.0f - 2.0f * f);
	const int32_t ii = static_cast<int32_t>(i);
	return Mix(Hash1(ii), Hash1(ii + 1), u);
}

float Noise2(float x, float y) {
	const float ix = std::floor(x), iy = std::floor(y);
	const float fx = x - ix, fy = y - iy;
	const float ux = fx * fx * (3.0f - 2.0f * fx);
	const float uy = fy * fy * (3.0f - 2.0f * fy);
	const int32_t xi = static_cast<int32_t>(ix), yi = static_cast<int32_t>(iy);
	const float a = Hash2(xi, yi), b = Hash2(xi + 1, yi);
	const float c = Hash2(xi, yi + 1), d = Hash2(xi + 1, yi + 1);
	return Mix(Mix(a, b, ux), Mix(c, d, ux), uy);
}

float Fbm2(float x, float y, int octaves) {
	float sum = 0.0f, amp = 0.5f, norm = 0.0f;
	for (int o = 0; o < octaves; ++o) {
		sum += amp * Noise2(x, y);
		norm += amp;
		x = x * 2.02f + 13.7f;
		y = y * 2.02f + 7.3f;
		amp *= 0.5f;
	}
	return sum / norm;
}

// ---------- Real 3D Background Terrain & Curved Ocean (>90 deg Earth Curve) ----------
// Continuous non-repeating arbitrary-X deterministic heightfield seamlessly joining the flat
// station shelf at ground_far_z with isotropic 2D domain-warped organic mountain massifs,
// curving bays, and 1D Voronoi-jittered coastal peaks opening onto the >90-deg curved ocean.
inline uint32_t Hash2DCoordU32(int64_t ix, int64_t iy, uint32_t s_lo, uint32_t s_hi, uint32_t salt) {
	const uint64_t ux = static_cast<uint64_t>(ix);
	const uint64_t uy = static_cast<uint64_t>(iy);
	uint32_t h = Pcg(static_cast<uint32_t>(ux) ^ salt);
	h = Pcg(h ^ static_cast<uint32_t>(ux >> 32));
	h = Pcg(h ^ (static_cast<uint32_t>(uy) + 0x9E3779B9u));
	h = Pcg(h ^ static_cast<uint32_t>(uy >> 32));
	h = Pcg(h ^ s_lo);
	h = Pcg(h ^ s_hi);
	return h;
}
inline double Hash2DCoord(int64_t ix, int64_t iy, uint32_t s_lo, uint32_t s_hi, uint32_t salt) {
	return static_cast<double>(Hash2DCoordU32(ix, iy, s_lo, s_hi, salt)) * (1.0 / 4294967296.0);
}
double Noise2D(double x, double y, uint32_t s_lo, uint32_t s_hi, uint32_t salt) {
	const double ix_d = std::floor(x), iy_d = std::floor(y);
	const double fx = x - ix_d, fy = y - iy_d;
	const double ux = fx * fx * (3.0 - 2.0 * fx);
	const double uy = fy * fy * (3.0 - 2.0 * fy);
	const int64_t xi = static_cast<int64_t>(ix_d), yi = static_cast<int64_t>(iy_d);
	const double a = Hash2DCoord(xi, yi, s_lo, s_hi, salt);
	const double b = Hash2DCoord(xi + 1, yi, s_lo, s_hi, salt);
	const double c = Hash2DCoord(xi, yi + 1, s_lo, s_hi, salt);
	const double d = Hash2DCoord(xi + 1, yi + 1, s_lo, s_hi, salt);
	const double ab = a + (b - a) * ux;
	const double cd = c + (d - c) * ux;
	return ab + (cd - ab) * uy;
}
double Fbm2D(double x, double y, uint32_t s_lo, uint32_t s_hi, uint32_t salt, int octaves) {
	double sum = 0.0, amp = 0.5, norm = 0.0;
	for (int o = 0; o < octaves; ++o) {
		sum += amp * Noise2D(x, y, s_lo, s_hi, salt + static_cast<uint32_t>(o) * 0x1003u);
		norm += amp;
		x = x * 2.02 + 13.7;
		y = y * 2.02 + 7.3;
		amp *= 0.5;
	}
	return sum / norm;
}
double Ridge2D(double x, double y, uint32_t s_lo, uint32_t s_hi, uint32_t salt, int octaves) {
	double sum = 0.0, amp = 0.5, norm = 0.0;
	for (int o = 0; o < octaves; ++o) {
		const double r = 1.0 - std::abs(Noise2D(x, y, s_lo, s_hi, salt + static_cast<uint32_t>(o) * 0x2017u) * 2.0 - 1.0);
		sum += amp * r * r;
		norm += amp;
		const double nx = x * 1.95 - y * 0.45 + 11.3;
		const double ny = x * 0.45 + y * 1.95 + 5.7;
		x = nx;
		y = ny;
		amp *= 0.5;
	}
	return sum / norm;
}
inline double SmoothStepD(double e0, double e1, double x) {
	const double t = std::clamp((x - e0) / (e1 - e0), 0.0, 1.0);
	return t * t * (3.0 - 2.0 * t);
}
inline double TerrainGaussD(double dx, double dz, double rx, double rz) {
	const double u = dx / rx;
	const double v = dz / rz;
	const double q = u * u + v * v;
	if (q > 14.0) return 0.0;
	return std::exp(-q);
}

float EvalTerrainHeightRaw(double surface_y, double ground_far_z, uint64_t terrain_seed, double x, double z) {
	const double sea_y = surface_y + static_cast<double>(kSeaLevelOffset);
	const double depth_t = std::max(ground_far_z - z, 0.0);
	// C1 seamless blend at z = ground_far_z (zero step/slope seam with station meadow shelf).
	const double land_start = SmoothStepD(0.0, 55.0, depth_t);
	if (land_start <= 0.0) return static_cast<float>(surface_y);

	const uint64_t eff_seed = terrain_seed ^ 0x81F33556F40E429DULL;
	const uint32_t s_lo = static_cast<uint32_t>(eff_seed);
	const uint32_t s_hi = static_cast<uint32_t>(eff_seed >> 32);

	// Strong isotropic 2D domain warp for natural curved fjords & coastlines (zero straight walls).
	const double wx = x + 78.0 * (Fbm2D(x * 0.0024 + 3.1, z * 0.0024 + 7.4, s_lo, s_hi, 0x11u, 2) - 0.5);
	const double wz = z + 78.0 * (Fbm2D(x * 0.0024 + 19.7, z * 0.0024 + 2.3, s_lo, s_hi, 0x29u, 2) - 0.5);

	// Mostly distant ocean (z ~ -720..-1380) with occasional (~12-15%) close coastal coves (z ~ -280..-500).
	const double bay_macro = Fbm2D(wx * 0.0014 + 5.2, wz * 0.0012 + 1.7, s_lo, s_hi, 0x35u, 2);
	const double cove_raw  = Fbm2D(wx * 0.00095 + 91.3, wz * 0.00075 + 14.2, s_lo, s_hi, 0x3Du, 2);
	const double cove_inlet = SmoothStepD(0.68, 0.85, cove_raw);
	const double coast_det = Fbm2D(wx * 0.0038 + 13.0, wz * 0.0038 + 9.0, s_lo, s_hi, 0x43u, 3);
	const double coast_dist = 960.0 + (bay_macro - 0.5) * 420.0 - cove_inlet * 540.0 + (coast_det - 0.5) * 180.0;
	const double coast_falloff = 1.0 - SmoothStepD(coast_dist - 180.0, coast_dist + 200.0, depth_t);
	const double bay_open = std::max(SmoothStepD(0.54, 0.26, bay_macro), cove_inlet);

	// Coastal plain & gentle sandy beach terrace sloping smoothly into the curved sea.
	const double plain_slope = SmoothStepD(std::max(110.0, coast_dist * 0.26), coast_dist + 40.0, depth_t);
	double base_h = surface_y + ((sea_y - 12.0) - surface_y) * plain_slope;
	const double beach_band = (1.0 - std::abs(SmoothStepD(sea_y - 2.0, sea_y + 6.0, base_h) * 2.0 - 1.0)) * (0.4 + 0.6 * bay_open);
	base_h += beach_band * 1.8;

	// Regional landform weights: plains, rolling hills, terraced plateaus/mesas, alpine mountain chains.
	const double reg_hill = Fbm2D(wx * 0.0019 + 41.0, wz * 0.0022 + 12.0, s_lo, s_hi, 0x51u, 2);
	const double reg_plat = Fbm2D(wx * 0.0021 + 73.0, wz * 0.0021 + 29.0, s_lo, s_hi, 0x57u, 3);
	const double reg_mtn  = Fbm2D(wx * 0.0015 + 17.0, wz * 0.0016 + 61.0, s_lo, s_hi, 0x5Du, 2);

	// 1. Rolling hills (mid-ground).
	const double hill_n = Fbm2D(wx * 0.0068 + 11.0, wz * 0.0068 + 23.0, s_lo, s_hi, 0x61u, 3);
	const double hill_env = SmoothStepD(50.0, 220.0, depth_t) * coast_falloff * (1.0 - 0.55 * bay_open);
	const double hills = (10.0 + 30.0 * SmoothStepD(0.28, 0.72, reg_hill)) * (hill_n * hill_n * 1.35) * hill_env;

	// 2. Terraced plateaus / mesas (flat elevated top, steep escarpment walls).
	const double p_raw = SmoothStepD(0.52, 0.74, reg_plat) * SmoothStepD(110.0, 290.0, depth_t) * coast_falloff * (1.0 - 0.75 * bay_open);
	const double p_wall = SmoothStepD(0.14, 0.38, p_raw);
	const double p_bench = SmoothStepD(0.66, 0.84, p_raw);
	const double plateau = (36.0 * p_wall + 16.0 * p_bench) * (0.90 + 0.10 * Fbm2D(wx * 0.014, wz * 0.014, s_lo, s_hi, 0x6Bu, 2));

	// 3. Two layered Voronoi mountain belts with angled ridge spurs (never wraps or repeats across X).
	auto eval_belt = [&](double cell_w, double present_p, double z_min, double z_span,
		double rx0, double rx_s, double rz0, double rz_s, double amp0, double amp_s,
		uint32_t salt_base, double spur_p) {
		const int64_t bci = static_cast<int64_t>(std::floor(wx / cell_w));
		double acc = 0.0;
		for (int64_t dc = -2; dc <= 2; ++dc) {
			const int64_t ci = bci + dc;
			if (Hash2DCoord(ci, 0, s_lo, s_hi, salt_base + 1u) >= present_p) continue;
			const double hx   = Hash2DCoord(ci, 0, s_lo, s_hi, salt_base + 2u);
			const double hz   = Hash2DCoord(ci, 0, s_lo, s_hi, salt_base + 3u);
			const double hrx  = Hash2DCoord(ci, 0, s_lo, s_hi, salt_base + 4u);
			const double hrz  = Hash2DCoord(ci, 0, s_lo, s_hi, salt_base + 5u);
			const double hamp = Hash2DCoord(ci, 0, s_lo, s_hi, salt_base + 6u);
			const double cx = (static_cast<double>(ci) + 0.14 + 0.72 * hx) * cell_w;
			const double cz = -(z_min + z_span * hz);
			const double rx = rx0 + rx_s * hrx;
			const double rz = rz0 + rz_s * hrz;
			const double amp = amp0 + amp_s * hamp;
			acc += amp * TerrainGaussD(wx - cx, wz - cz, rx, rz);
			if (Hash2DCoord(ci, 0, s_lo, s_hi, salt_base + 7u) < spur_p) {
				const double ang = Hash2DCoord(ci, 0, s_lo, s_hi, salt_base + 8u) * 6.283185307179586;
				const double dist_s = 55.0 + 55.0 * Hash2DCoord(ci, 0, s_lo, s_hi, salt_base + 9u);
				const double sdx = std::cos(ang) * dist_s;
				const double sdz = std::sin(ang) * dist_s * 0.75;
				acc += (0.68 * amp) * TerrainGaussD(wx - (cx + sdx), wz - (cz + sdz), rx * 0.74, rz * 0.76);
				if (Hash2DCoord(ci, 0, s_lo, s_hi, salt_base + 10u) < 0.55) {
					acc += (0.50 * amp) * TerrainGaussD(wx - (cx - sdx * 0.9), wz - (cz - sdz * 0.8), rx * 0.68, rz * 0.72);
				}
			}
		}
		return acc;
	};

	const double belt_mid = eval_belt(250.0, 0.74, 340.0, 260.0, 46.0, 32.0, 105.0, 50.0, 0.36, 0.44, 0xA00u, 0.55);
	const double belt_far = eval_belt(230.0, 0.84, 620.0, 380.0, 56.0, 40.0, 145.0, 70.0, 0.62, 0.48, 0xB00u, 0.72);
	const double ridge_chain = Ridge2D(wx * 0.0028 + 5.0, wz * 0.0028 + 17.0, s_lo, s_hi, 0x83u, 4);
	const double ridge_fine  = Ridge2D(wx * 0.0115 + 31.0, wz * 0.0115 + 13.0, s_lo, s_hi, 0x97u, 2);
	const double bay_suppress = 1.0 - 0.76 * bay_open;
	const double chain_mask = SmoothStepD(0.46, 0.82, reg_mtn) * SmoothStepD(200.0, 540.0, depth_t) * bay_suppress;
	const double peak_mask = std::min(1.25, (belt_mid + belt_far) * (0.40 + 0.60 * bay_suppress) + 0.55 * chain_mask);

	const double alpine = 128.0 * (0.34 + 0.66 * ridge_chain) * std::pow(peak_mask, 1.10) * coast_falloff;
	const double detail = 11.0 * (ridge_fine - 0.42) * std::min(1.0, peak_mask) * coast_falloff;
	const double strait_low = (1.0 - std::min(1.0, peak_mask)) * bay_open * SmoothStepD(160.0, 480.0, depth_t) * 10.0;

	double h = base_h + hills + plateau + alpine + detail - strait_low;
	h = (sea_y - 12.0) + (h - (sea_y - 12.0)) * coast_falloff;
	return static_cast<float>(surface_y + (h - surface_y) * land_start);
}

Vec3f ShadeCurvedOcean(const SkyState& s, const Vec3f& o, const Vec3f& d, const Vec3f& p, float dist, bool curved) {
	(void)curved;
	const float sea_y = s.surface_y + kSeaLevelOffset;
	const float R = kOceanCylinderRadius;

	// Exact zero-cancellation horizontal cylinder normal & continuous arc coordinate along X-axis cylinder.
	const float inv_r = 1.0f / R;
	const float ny_rel = 1.0f + (p.y - sea_y) * inv_r;
	const float nz_rel = p.z * inv_r;
	const Vec3f n = SafeNormalize(Vec3f(0.0f, ny_rel, nz_rel), Vec3f(0.0f, 1.0f, 0.0f));
	const float arc_s = -R * std::atan2(-nz_rel, ny_rel);
	const Vec3f t_arc(0.0f, n.z, -n.y);

	// Lean distance- & grazing-attenuated 1-octave animated wave ripples across real km viewing distances.
	const float grazing = SmoothStep(0.012f, 0.14f, std::abs(Dot(d, n)));
	const float wave_fade = std::exp(-dist * 0.00022f) * grazing;
	const float drift = s.cloud_time * 1.15f;
	const float w0 = Noise2(p.x * 0.042f + drift * 0.18f, arc_s * 0.062f - drift * 0.34f);
	const float wx = Noise2((p.x + 2.5f) * 0.042f + drift * 0.18f, arc_s * 0.062f - drift * 0.34f);
	const float wz = Noise2(p.x * 0.042f + drift * 0.18f, (arc_s + 2.5f) * 0.062f - drift * 0.34f);
	const float ripple_x = (wx - w0) * 0.42f * wave_fade;
	const float ripple_z = (wz - w0) * 0.56f * wave_fade;
	const Vec3f nw = SafeNormalize(n - Vec3f(ripple_x, 0.0f, 0.0f) - t_arc * ripple_z, n);

	const Vec3f v = -d;
	const float ndv = std::max(Dot(nw, v), 0.0f);
	const float fresnel = 0.04f + 0.96f * std::pow(1.0f - ndv, 4.2f);

	Vec3f water_body = Mix(Vec3f(0.03f, 0.14f, 0.29f), Vec3f(0.06f, 0.26f, 0.44f), 0.35f + 0.65f * w0);
	const float foam = 0.0f;

	// Sky reflection along reflected ray.
	const Vec3f refl = d - nw * (2.0f * Dot(d, nw));
	const float refl_up = std::max(refl.y, 0.0f);
	Vec3f sky_refl = Mix(s.horizon, s.zenith, SmoothStep(0.0f, 1.0f, std::pow(refl_up, 0.55f)));

	// True parallel 1 AU sunlight glitter trail aligned directly with the planetary sun direction!
	const Vec3f l_sun = SafeNormalize(Vec3f(s.sun_sphere.x, s.sun_sphere.y, s.sun_sphere.z), s.sun_dir);
	const float sun_vis = SmoothStep(-0.14f, 0.03f, l_sun.y + 0.05f) * (1.0f - s.night * 0.92f);
	const Vec3f h_sun = SafeNormalize(l_sun + v, nw);
	const float spec_tight = std::pow(std::max(Dot(nw, h_sun), 0.0f), 110.0f);
	const float spec_broad = std::pow(std::max(Dot(nw, h_sun), 0.0f), 16.0f);
	const Vec3f sun_glint = s.sun_tint * (sun_vis * (spec_tight * 2.15f + spec_broad * 0.34f));

	// Subtle moon glitter path at night.
	const Vec3f h_moon = SafeNormalize(s.moon_dir + v, nw);
	const float m_spec = std::pow(std::max(Dot(nw, h_moon), 0.0f), 64.0f) * s.night * SmoothStep(-0.04f, 0.05f, s.moon_dir.y);
	const Vec3f moon_glint = Vec3f(0.55f, 0.68f, 0.96f) * (m_spec * 0.55f);

	const Vec3f lit_body = water_body * (s.ambient * 0.85f + s.sun_color * (0.45f * std::max(Dot(nw, s.sun_dir), 0.0f)) + s.moon_color * 0.8f);
	Vec3f col = Mix(lit_body, sky_refl, Saturate(fresnel * 0.88f + 0.14f));
	col += sun_glint + moon_glint;
	col = Mix(col, Mix(Vec3f(0.88f, 0.93f, 0.98f), s.horizon, 0.25f), Saturate(foam * 0.82f));
	// Real clear-day atmospheric haze tuned for 12-46 km ocean horizon visibility.
	const float haze_dist = std::min(dist, 45000.0f);
	const float fog = (1.0f - std::exp(-haze_dist * 0.000095f)) * 0.65f;
	(void)o;
	return Mix(col, s.horizon, fog);
}

// ---------- Cute 3D Celestial Sun (mirrored line-for-line in raytrace.comp / WebGL2 / WebGPU) ----------
float CuteSdEllipse(float px, float py, float rx, float ry) {
	const float nx = px / rx;
	const float ny = py / ry;
	return (std::sqrt(nx * nx + ny * ny) - 1.0f) * std::min(rx, ry);
}

float CuteSdSegment(float px, float py, float ax, float ay, float bx, float by) {
	const float pax = px - ax, pay = py - ay;
	const float bax = bx - ax, bay = by - ay;
	const float denom = std::max(bax * bax + bay * bay, 1e-8f);
	const float h = Saturate((pax * bax + pay * bay) / denom);
	const float dx = pax - bax * h, dy = pay - bay * h;
	return std::sqrt(dx * dx + dy * dy);
}

float CuteSdParabolaArc(float px, float py, float half_w, float k) {
	const float cx = std::clamp(px, -half_w, half_w);
	const float cy = k * cx * cx;
	const float dx = px - cx;
	const float dy = py - cy;
	if (std::abs(px) <= half_w) {
		const float slope = 2.0f * k * cx;
		return std::abs(dy) / std::sqrt(1.0f + slope * slope);
	}
	return std::sqrt(dx * dx + dy * dy);
}

void EvalCuteSun(const SkyState& s, const Vec3f& o, const Vec3f& d, Vec3f& col, float& sun_mask) {
	sun_mask = 0.0f;
	const float R = s.sun_sphere.w;
	if (R <= 1.0f) return;

	// Scale camera offset into normalized sun-radius units (~1e-8) so 1 AU ray-sphere math
	// uses Lagrange cross products with ZERO float32 catastrophic cancellation.
	const float sea_y = s.surface_y + kSeaLevelOffset;
	constexpr float kScaleToGpu = kSunGpuRadius / static_cast<float>(kSunRadiusMeters);
	const Vec3f o_gpu = (o - Vec3f(0.0f, sea_y, 0.0f)) * kScaleToGpu;
	const Vec3f C(s.sun_sphere.x, s.sun_sphere.y, s.sun_sphere.z);
	const Vec3f oc = o_gpu - C;
	const float b = Dot(oc, d);
	const float t_closest = -b;
	if (t_closest <= 0.0f) return;

	// Double cross product gives exact perpendicular vector q without (oc + d*t_closest) cancellation.
	const Vec3f oc_cross_d = Cross(oc, d);
	const float perp = Length(oc_cross_d);
	const float rho = perp / R;
	if (rho > 3.6f) return;
	const Vec3f q = Cross(d, oc_cross_d);

	const float yaw = s.sun_pose.x;
	const float pitch = s.sun_pose.y;
	const float roll = s.sun_pose.z;
	const float anim_time = s.sun_pose.w;
	const float gaze_x = s.sun_eyes.x;
	const float gaze_y = s.sun_eyes.y;
	const float blink_l = s.sun_eyes.z;
	const float blink_r = s.sun_eyes.w;
	const float mouth_smile = s.sun_face.x;
	const float mouth_o = s.sun_face.y;
	const float brow_asym = s.sun_face.z;
	const float blush_perk = s.sun_face.w;

	// Warm golden atmospheric glow halo (fades smoothly to zero before cutoff so no ring appears)
	const Vec3f halo_tint = Mix(Vec3f(1.0f, 0.86f, 0.42f), s.sun_tint, 0.5f);
	const float halo_fade = SmoothStep(3.6f, 1.25f, rho);
	const float halo = (std::exp(-std::max(rho - 0.85f, 0.0f) * 1.75f) * 0.46f
		+ std::exp(-std::max(rho - 0.95f, 0.0f) * 0.80f) * 0.15f) * halo_fade;
	col += halo_tint * halo;

	// World-space 3D orthonormal face frame (yaw=pitch=roll=0 faces +Z; reacting sets face_fwd = dir(pod - sun))
	const float cyw = std::cos(yaw), syw = std::sin(yaw);
	const float cpt = std::cos(pitch), spt = std::sin(pitch);
	const float crl = std::cos(roll), srl = std::sin(roll);
	const Vec3f r1(cyw, 0.0f, -syw);
	const Vec3f face_fwd(syw * cpt, spt, cyw * cpt);
	const Vec3f u1(-syw * spt, cpt, -cyw * spt);
	const Vec3f face_right = r1 * crl + u1 * srl;
	const Vec3f face_up    = u1 * crl - r1 * srl;

	// 12 animated scalloped golden sunbeam petals
	if (rho < 1.55f) {
		const float ang = std::atan2(Dot(q, face_up), Dot(q, face_right));
		const float phase = ang + anim_time * 0.16f;
		const float petal = std::pow(0.5f + 0.5f * std::cos(phase * 12.0f), 1.6f);
		const float breath = 1.0f + 0.045f * std::sin(anim_time * 2.4f + phase * 3.0f) + 0.08f * blush_perk;
		const float ray_outer = 1.02f + (0.28f * petal + 0.04f) * breath;
		const float petal_mask = SmoothStep(ray_outer + 0.045f, ray_outer - 0.025f, rho)
			* SmoothStep(0.88f, 1.01f, rho);
		if (petal_mask > 0.001f) {
			const float tip_t = Saturate((rho - 0.96f) / std::max(ray_outer - 0.96f, 0.05f));
			const Vec3f p_base = Mix(Vec3f(1.0f, 0.72f, 0.24f), s.sun_tint, 0.35f);
			const Vec3f p_tip  = Mix(Vec3f(1.0f, 0.95f, 0.55f), s.sun_tint, 0.25f);
			const Vec3f p_col  = Mix(p_base, p_tip, tip_t) * (1.02f + 0.12f * petal);
			col = Mix(col, p_col, petal_mask * 0.92f);
			sun_mask = std::max(sun_mask, petal_mask * 0.62f);
		}
	}

	// Plump 3D shaded sun sphere + curved expressive face SDFs
	if (rho < 1.0f) {
		const float dz_n = std::sqrt(std::max(1.0f - rho * rho, 0.0f));
		const Vec3f N = q * (1.0f / R) - d * dz_n;
		{
			const float ndv = std::max(Dot(N, -d), 0.0f);

			const Vec3f key_dir = SafeNormalize(face_fwd * 0.75f + face_up * 0.48f - face_right * 0.42f, face_fwd);
			const float ndl = std::max(Dot(N, key_dir), 0.0f);
			const float gran = 0.97f + 0.03f * Fbm2(N.x * 7.5f + anim_time * 0.08f, N.y * 7.5f - anim_time * 0.06f, 2);

			const Vec3f sun_edge = Mix(Vec3f(1.0f, 0.62f, 0.20f), s.sun_tint, 0.25f);
			const Vec3f sun_mid  = Mix(Vec3f(1.0f, 0.85f, 0.32f), s.sun_tint, 0.25f);
			const Vec3f sun_warm = Mix(Vec3f(1.0f, 0.97f, 0.68f), s.sun_tint, 0.18f);

			Vec3f sc = Mix(sun_edge, sun_mid, SmoothStep(0.05f, 0.58f, ndv));
			sc = Mix(sc, sun_warm, SmoothStep(0.42f, 0.96f, ndl) * 0.72f);
			sc *= gran;
			sc += Vec3f(1.0f, 0.93f, 0.65f) * (std::pow(1.0f - ndv, 3.0f) * 0.42f);

			// Expressive 3D face mapped across the front hemisphere
			if (Dot(N, face_fwd) > 0.0f) {
				const float fx = Dot(N, face_right);
				const float fy = Dot(N, face_up);
				const float aa = 0.020f;

				const Vec3f ink(0.24f, 0.11f, 0.05f);
				const Vec3f cheek_col(1.0f, 0.44f, 0.36f);
				const Vec3f mouth_in(0.56f, 0.17f, 0.12f);
				const Vec3f tongue_col(1.0f, 0.52f, 0.52f);
				const Vec3f shine_col(1.0f, 1.0f, 0.96f);

				// 1. Soft rosy cheeks
				const float ch_l = CuteSdEllipse(fx + 0.42f, fy + 0.07f, 0.155f, 0.095f);
				const float ch_r = CuteSdEllipse(fx - 0.42f, fy + 0.07f, 0.155f, 0.095f);
				const float ch_m = SmoothStep(0.065f, -0.04f, std::min(ch_l, ch_r));
				sc = Mix(sc, cheek_col, ch_m * (0.48f + 0.34f * blush_perk));

				// 2. Eyes (open oval + twin catchlights, blink squish, happy '^' wink, or '> <' wince/sneeze)
				const float gx = gaze_x * 0.055f;
				const float gy = gaze_y * 0.045f;
				for (int side = 0; side < 2; ++side) {
					const float ex = (side == 0) ? -0.25f : 0.25f;
					const float ey = 0.10f;
					const float b_val = (side == 0) ? blink_l : blink_r;
					const float happy_w = Saturate(-b_val);
					const float wince_w = Saturate(b_val - 1.0f);
					const float squish = Saturate(b_val);

					if (happy_w > 0.01f) {
						const float lx = fx - ex;
						const float ly = fy - (ey + 0.045f);
						const float arc_d = CuteSdParabolaArc(lx, ly, 0.105f, -6.5f) - 0.026f;
						const float arc_m = SmoothStep(aa, -aa, arc_d);
						sc = Mix(sc, ink, arc_m * happy_w);
					}
					if (wince_w > 0.01f) {
						const float sgn = (side == 0) ? 1.0f : -1.0f;
						const float d1 = CuteSdSegment(fx, fy, ex - sgn * 0.075f, ey + 0.055f, ex + sgn * 0.055f, ey);
						const float d2 = CuteSdSegment(fx, fy, ex + sgn * 0.055f, ey, ex - sgn * 0.075f, ey - 0.055f);
						const float wm = SmoothStep(aa, -aa, std::min(d1, d2) - 0.022f);
						sc = Mix(sc, ink, wm * wince_w);
					}
					const float open_w = (1.0f - happy_w) * (1.0f - wince_w);
					if (open_w > 0.01f) {
						const float ox = fx - (ex + gx);
						const float oy = fy - (ey + gy);
						const float ry = Mix(0.112f, 0.018f, squish);
						const float eye_d = CuteSdEllipse(ox, oy, 0.095f, ry);
						const float eye_m = SmoothStep(aa, -aa, eye_d);
						sc = Mix(sc, ink, eye_m * open_w);

						if (squish < 0.55f) {
							const float shine_fade = 1.0f - SmoothStep(0.15f, 0.55f, squish);
							const float s1_d = CuteSdEllipse(ox + 0.032f, oy - 0.042f, 0.033f, 0.036f);
							const float s2_d = CuteSdEllipse(ox - 0.034f, oy + 0.038f, 0.016f, 0.016f);
							const float s_m = std::max(SmoothStep(0.012f, -0.008f, s1_d), SmoothStep(0.010f, -0.006f, s2_d));
							sc = Mix(sc, shine_col, s_m * eye_m * shine_fade * open_w);
						}
					}
				}

				// 3. Delicate expressive eyebrows
				for (int side = 0; side < 2; ++side) {
					const float bx_c = (side == 0) ? -0.25f : 0.25f;
					const float by_c = (side == 0)
						? (0.265f + std::max(-brow_asym, 0.0f) * 0.055f - std::max(brow_asym, 0.0f) * 0.015f)
						: (0.265f + std::abs(brow_asym) * 0.065f);
					const float tilt = (side == 0) ? (0.14f * std::max(brow_asym, 0.0f)) : (-0.10f * brow_asym);
					const float lbx = fx - bx_c;
					const float lby = fy - (by_c + 0.018f) - tilt * lbx;
					const float br_d = CuteSdParabolaArc(lbx, lby, 0.082f, -2.6f) - 0.015f;
					sc = Mix(sc, ink, SmoothStep(0.016f, -0.014f, br_d) * 0.78f);
				}

				// 4. Mouth: sweet smiling curve / joyful open 'D' grin, morphing cleanly into curious 'o'
				const float smile_w = 1.0f - SmoothStep(0.06f, 0.36f, mouth_o);
				if (smile_w > 0.01f) {
					if (mouth_smile <= 0.06f) {
						const float m_d = CuteSdParabolaArc(fx, fy + 0.195f, 0.155f, 2.8f) - 0.023f;
						sc = Mix(sc, ink, SmoothStep(aa, -aa, m_d) * smile_w);
					} else {
						const float half_w = 0.165f + 0.025f * mouth_smile;
						const float u = fx / half_w;
						const float depth = Mix(0.015f, 0.170f, mouth_smile);
						const float y_top = -0.115f + 0.024f * u * u;
						const float y_bot = y_top - depth * std::max(0.0f, 1.0f - u * u);
						const float inside_x = std::abs(u) <= 1.0f ? 1.0f : 0.0f;
						const float d_top = (fy - y_top);
						const float d_bot = (y_bot - fy);
						const float d_edge = std::abs(fx) - half_w;
						const float in_sdf = std::max(std::max(d_top, d_bot), d_edge);
						// Soft ink outline around open grin + berry interior + cute pink tongue peek
						const float grin_arc = CuteSdParabolaArc(fx, fy + 0.195f, 0.155f, 2.8f) - 0.023f;
						const float blend_open = SmoothStep(0.06f, 0.25f, mouth_smile);
						const float out_m = SmoothStep(0.020f, -0.008f, in_sdf) * inside_x;
						const float fill_m = SmoothStep(-0.004f, -0.022f, in_sdf) * inside_x;
						const float tng_d = CuteSdEllipse(fx, fy + 0.255f, 0.090f, 0.056f);
						const float tng_m = SmoothStep(0.014f, -0.012f, tng_d) * fill_m;
						sc = Mix(sc, ink, SmoothStep(aa, -aa, grin_arc) * (1.0f - blend_open) * smile_w);
						sc = Mix(sc, ink, out_m * blend_open * smile_w);
						sc = Mix(sc, mouth_in, fill_m * blend_open * smile_w);
						sc = Mix(sc, tongue_col, tng_m * blend_open * smile_w);
					}
				}
				const float om_w = SmoothStep(0.18f, 0.52f, mouth_o);
				if (om_w > 0.01f) {
					const float o_scale = Mix(0.74f, 1.0f, Saturate((mouth_o - 0.35f) / 0.65f));
					const float od = CuteSdEllipse(fx, fy + 0.175f, 0.068f * o_scale, 0.082f * o_scale);
					const float out_m = SmoothStep(0.022f, 0.002f, od);
					const float fill_m = SmoothStep(0.002f, -0.016f, od);
					const float tng_d = CuteSdEllipse(fx, fy + 0.175f + 0.045f * o_scale, 0.044f * o_scale, 0.032f * o_scale);
					const float tng_m = SmoothStep(0.012f, -0.010f, tng_d) * fill_m;
					sc = Mix(sc, ink, out_m * om_w);
					sc = Mix(sc, mouth_in, fill_m * om_w);
					sc = Mix(sc, tongue_col, tng_m * om_w);
				}
			}

			const float edge_aa = SmoothStep(1.006f, 0.992f, rho);
			col = Mix(col, sc, edge_aa);
			sun_mask = std::max(sun_mask, edge_aa);
		}
	}
}

// ---------- Distant 3D Sky Spectacles (Rocket Launch, Fireworks, Meteor) ----------
void EvalSkyEvent(const SkyState& s, const Vec3f& o, const Vec3f& d, Vec3f& col) {
	const float u = s.sky_event_a.w;
	const int kind = static_cast<int>(s.sky_event_b.z + 0.5f);
	if (u <= 0.0f || kind <= 0 || d.z >= -1e-4f) return;

	const float ez = s.sky_event_a.z;
	const float t = (ez - o.z) / d.z;
	if (t <= 0.0f) return;
	const float hx = s.sky_event_a.x;
	const float hy = s.sky_event_a.y;
	const float aux_x = s.sky_event_b.x;
	const float aux_y = s.sky_event_b.y;
	const float seed = s.sky_event_b.w;
	const float rx = (o.x - hx) + d.x * t;
	const float ry = (o.y - hy) + d.y * t;

	if (kind == 1) {
		// Distant Rocket Launch: billowing smoke contrail + bright flame plume + capsule w/ red nosecone
		const float alen = std::max(std::sqrt(aux_x * aux_x + aux_y * aux_y), 1e-6f);
		const float ax = aux_x / alen, ay = aux_y / alen;
		const float along = rx * ax + ry * ay;
		const float across = -rx * ay + ry * ax;
		if (along > 110.0f || along < -460.0f || std::abs(across) > 115.0f) return;

		const float vis = SmoothStep(0.0f, 0.06f, u) * (1.0f - SmoothStep(0.88f, 1.0f, u));
		// Billowing smoke contrail behind engine
		if (along < -6.0f) {
			const float back = -along - 6.0f;
			const float puff_n = Noise1(back * 0.045f + seed * 3.1f) * 2.0f - 1.0f;
			const float puff_w = Noise1(back * 0.085f + seed * 7.3f);
			const float half_w = 5.5f + back * 0.055f + puff_w * 4.5f;
			const float dc = std::abs(across - puff_n * (1.8f + back * 0.015f));
			const float smoke = SmoothStep(half_w + 4.0f, half_w * 0.25f, dc)
				* std::exp(-back * 0.0045f) * SmoothStep(440.0f, 240.0f, back);
			const float glow_w = std::exp(-back * 0.032f);
			const Vec3f sc = Mix(s.cloud_color * 1.08f, Vec3f(1.0f, 0.80f, 0.48f), glow_w);
			col = Mix(col, sc, Saturate(smoke * 0.90f) * vis);
		}
		// Blazing engine flame
		if (along >= -58.0f && along <= -4.0f) {
			const float flicker = 0.85f + 0.15f * std::sin(u * 140.0f + along * 0.5f);
			const float fl_len = SmoothStep(-58.0f, -16.0f, along) * SmoothStep(-4.0f, -10.0f, along);
			const float fl_w = std::exp(-std::abs(across) / (5.5f * flicker));
			const float core = std::exp(-std::abs(across) / 2.6f) * SmoothStep(-32.0f, -10.0f, along);
			col += (Vec3f(1.0f, 0.52f, 0.12f) * (fl_w * fl_len * 1.55f)
			      + Vec3f(1.0f, 0.96f, 0.72f) * (core * fl_len * 1.45f)) * vis;
		}
		// Warm atmospheric glow around launch head (smoothly fades to zero before box edge)
		const float hdist = std::sqrt(along * along + across * across);
		col += Vec3f(1.0f, 0.78f, 0.42f) * (std::exp(-hdist * 0.035f) * SmoothStep(100.0f, 30.0f, hdist) * 0.35f * vis);
		// Sleek rocket fuselage + red nosecone + fins
		if (along >= -12.0f && along <= 22.0f && std::abs(across) <= 13.0f) {
			const float nose_t = Saturate((along - 6.0f) / 15.0f);
			const float body_hw = (along > 6.0f) ? (5.2f * (1.0f - nose_t)) : 5.2f;
			const float body_m = SmoothStep(body_hw + 1.2f, body_hw - 0.8f, std::abs(across))
				* SmoothStep(-12.0f, -9.5f, along) * SmoothStep(22.0f, 19.5f, along);
			const float fin_hw = 5.0f + 7.5f * Saturate((-along - 3.0f) / 8.0f);
			const float fin_m = (along >= -12.0f && along <= -2.0f)
				? SmoothStep(fin_hw + 1.2f, fin_hw - 0.8f, std::abs(across)) * SmoothStep(-12.0f, -10.5f, along)
				: 0.0f;
			const Vec3f hull_col = (along > 6.0f) ? Vec3f(0.92f, 0.24f, 0.20f)
				: Vec3f(0.94f, 0.95f, 0.98f) * (0.85f + 0.15f * (1.0f - std::abs(across) / 5.5f));
			col = Mix(col, Vec3f(0.88f, 0.22f, 0.18f), fin_m * vis);
			col = Mix(col, hull_col, body_m * vis);
		}
		return;
	}

	if (kind == 2) {
		// Distant Fireworks: rising sparkling shell followed by 16-arm drooping starburst bloom
		const float kBurstStart = 0.35f;
		if (u < kBurstStart) {
			const float au = u / kBurstStart;
			const float sx = hx - aux_x * (1.0f - au);
			const float sy = hy - aux_y * (1.0f - au);
			const float alen = std::max(std::sqrt(aux_x * aux_x + aux_y * aux_y), 1e-6f);
			const float ax = aux_x / alen, ay = aux_y / alen;
			const float srx = (o.x - sx) + d.x * t, sry = (o.y - sy) + d.y * t;
			const float along = srx * ax + sry * ay;
			const float across = -srx * ay + srx * 0.0f + sry * ax;
			const float hdist = std::sqrt(srx * srx + sry * sry);
			col += Vec3f(1.0f, 0.90f, 0.56f) * (std::exp(-hdist * 0.11f) * 1.6f);
			if (along < 0.0f && along > -130.0f && std::abs(across) < 10.0f) {
				const float tail = std::exp(along * 0.022f) * std::exp(-std::abs(across) / 2.8f);
				col += Vec3f(1.0f, 0.72f, 0.32f) * (tail * 0.95f);
			}
			return;
		}
		const float bu = Saturate((u - kBurstStart) / (1.0f - kBurstStart));
		const float rdist = std::sqrt(rx * rx + ry * ry);
		if (rdist > 205.0f) return;
		const float fade = 1.0f - SmoothStep(0.60f, 1.0f, bu);
		// Central burst flash
		col += Vec3f(1.0f, 0.96f, 0.80f) * (std::exp(-bu * 8.5f) * std::exp(-rdist * 0.032f) * 1.85f);

		const int pal_id = static_cast<int>(seed * 3.0f) % 3;
		const Vec3f c_a = (pal_id == 0) ? Vec3f(1.0f, 0.86f, 0.25f)
			: ((pal_id == 1) ? Vec3f(0.28f, 0.92f, 1.0f) : Vec3f(1.0f, 0.38f, 0.56f));
		const Vec3f c_b = (pal_id == 0) ? Vec3f(1.0f, 0.34f, 0.26f)
			: ((pal_id == 1) ? Vec3f(1.0f, 0.36f, 0.88f) : Vec3f(0.45f, 1.0f, 0.68f));

		const float radius = 148.0f * std::pow(bu, 0.58f);
		const float droop = 48.0f * bu * bu;
		const int sbase = static_cast<int>(seed * 53.0f);
		Vec3f acc(0.0f);
		for (int k = 0; k < 16; ++k) {
			const float jitter = (Hash1(sbase + k * 7) - 0.5f) * 0.16f;
			const float ang = (static_cast<float>(k) / 16.0f) * 6.2831853f + jitter;
			const float spd = 0.72f + 0.42f * Hash1(sbase + k * 13 + 3);
			const float dx_k = std::cos(ang), dy_k = std::sin(ang);
			const float ex = dx_k * radius * spd;
			const float ey = dy_k * radius * spd - droop * spd;
			const float tx = dx_k * radius * spd * 0.58f;
			const float ty = dy_k * radius * spd * 0.58f - droop * spd * 0.45f;
			const float hd = std::sqrt((rx - ex) * (rx - ex) + (ry - ey) * (ry - ey));
			const float sd_l = CuteSdSegment(rx, ry, tx, ty, ex, ey);
			const float twinkle = 0.78f + 0.22f * std::sin(bu * 36.0f + static_cast<float>(k) * 2.3f);
			const Vec3f arm_col = (k % 2 == 0) ? c_a : c_b;
			const float head_glow = std::exp(-hd * 0.14f) * 1.35f * twinkle;
			const float trail_glow = std::exp(-sd_l * 0.22f) * 0.52f;
			acc += arm_col * (head_glow + trail_glow);
		}
		col += acc * fade;
		return;
	}

	if (kind == 3) {
		// Distant Meteor: blazing white-cyan head + amber corona + long plasma tail w/ embers
		const float alen = std::max(std::sqrt(aux_x * aux_x + aux_y * aux_y), 1e-6f);
		const float ax = aux_x / alen, ay = aux_y / alen;
		const float along = rx * ax + ry * ay;
		const float across = -rx * ay + ry * ax;
		if (along > 120.0f || along < -380.0f || std::abs(across) > 120.0f) return;

		const float vis = SmoothStep(0.0f, 0.10f, u) * (1.0f - SmoothStep(0.78f, 1.0f, u));
		const float hdist = std::sqrt(along * along + across * across);
		// Blazing head + warm golden corona (smoothly fades to zero before box edge)
		const float hfade = SmoothStep(115.0f, 28.0f, hdist);
		col += (Vec3f(0.88f, 0.98f, 1.0f) * (std::exp(-hdist * 0.10f) * 2.4f)
		      + Vec3f(1.0f, 0.68f, 0.25f) * (std::exp(-hdist * 0.042f) * 0.95f)) * hfade * vis;
		// Long tapered plasma tail
		if (along < 4.0f) {
			const float back = std::max(-along, 0.0f);
			const float taper = std::max(1.0f - back / 360.0f, 0.12f);
			const float tfade = SmoothStep(375.0f, 240.0f, back) * SmoothStep(115.0f, 40.0f, std::abs(across));
			const float core = std::exp(-std::abs(across) / (3.8f * taper)) * std::exp(-back * 0.0085f);
			const float halo = std::exp(-std::abs(across) / (11.5f * taper)) * std::exp(-back * 0.011f);
			const float ember = SmoothStep(0.65f, 0.95f, Noise2(back * 0.09f + seed * 5.0f, across * 0.18f))
				* std::exp(-std::abs(across) / (15.0f * taper)) * std::exp(-back * 0.009f);
			const Vec3f tail_col = Mix(Vec3f(0.70f, 0.94f, 1.0f), Vec3f(1.0f, 0.54f, 0.18f), Saturate(back / 190.0f));
			col += (tail_col * (core * 1.45f + halo * 0.55f) + Vec3f(1.0f, 0.85f, 0.42f) * (ember * 0.75f)) * tfade * vis;
		}
	}
}

// ---------- Sky dome (gradient + cute 3D sun + sky events + stars + moon + clouds) ----------
Vec3f SkyDomeColor(const SkyState& s, const Vec3f& o, const Vec3f& d) {
	const float up = std::max(d.y, 0.0f);
	// Smooth Rayleigh-style zenith-to-horizon gradient with subtle horizon glow band
	Vec3f col = Mix(s.horizon, s.zenith, SmoothStep(0.0f, 1.0f, std::pow(up, 0.46f)));
	col = Mix(col, s.horizon * 1.08f, std::exp(-up * 9.0f) * 0.25f);

	// Sun glow + Mie scattering halo (+ fallback crisp disk when cute sun sphere is inactive)
	const float sd = std::max(Dot(d, s.sun_dir), 0.0f);
	const float sun_vis = SmoothStep(-0.12f, 0.05f, s.sun_dir.y);
	col += s.sun_tint * (sun_vis * (0.20f * std::pow(sd, 3.5f) + 0.30f * std::pow(sd, 32.0f)));
	float cute_sun_mask = 0.0f;
	if (s.sun_sphere.w > 1.0f) {
		EvalCuteSun(s, o, d, col, cute_sun_mask);
	} else {
		col += s.sun_tint * (sun_vis * 5.5f * SmoothStep(0.99945f, 0.99972f, sd));
	}
	EvalSkyEvent(s, o, d, col);

	// Rich multi-scale starfield + luminous moon at night/twilight
	if (s.night > 0.01f && d.y > 0.0f) {
		const float elev_fade = SmoothStep(0.01f, 0.14f, d.y);
		// Layer A: brighter hero stars (visible cleanly even at 1 spp)
		{
			const float sc = 115.0f;
			const float qx = d.x * sc, qy = d.y * sc, qz = d.z * sc;
			const int32_t cx = static_cast<int32_t>(std::floor(qx));
			const int32_t cy = static_cast<int32_t>(std::floor(qy));
			const int32_t cz = static_cast<int32_t>(std::floor(qz));
			const float h = Hash3(cx, cy, cz);
			if (h > 0.978f) {
				const float jx = static_cast<float>(cx) + 0.5f + (Hash3(cx + 7, cy, cz) - 0.5f) * 0.65f;
				const float jy = static_cast<float>(cy) + 0.5f + (Hash3(cx, cy + 13, cz) - 0.5f) * 0.65f;
				const float jz = static_cast<float>(cz) + 0.5f + (Hash3(cx, cy, cz + 29) - 0.5f) * 0.65f;
				const float dist = Length(Vec3f(qx - jx, qy - jy, qz - jz));
				const float mag = (h - 0.978f) / 0.022f;
				const float star = SmoothStep(0.28f, 0.03f, dist) * (0.45f + 0.95f * mag) * s.night * elev_fade;
				const float tint_h = Hash3(cx + 41, cy + 19, cz + 3);
				const Vec3f star_col = (tint_h < 0.35f) ? Vec3f(0.78f, 0.88f, 1.0f)
					: ((tint_h < 0.72f) ? Vec3f(0.96f, 0.97f, 1.0f) : Vec3f(1.0f, 0.90f, 0.74f));
				col += star_col * (star * 1.45f);
			}
		}
		// Layer B: finer background stars
		{
			const float sc = 210.0f;
			const float qx = d.x * sc, qy = d.y * sc, qz = d.z * sc;
			const int32_t cx = static_cast<int32_t>(std::floor(qx));
			const int32_t cy = static_cast<int32_t>(std::floor(qy));
			const int32_t cz = static_cast<int32_t>(std::floor(qz));
			const float h = Hash3(cx + 101, cy + 211, cz + 307);
			if (h > 0.986f) {
				const float jx = static_cast<float>(cx) + 0.5f + (Hash3(cx + 17, cy, cz) - 0.5f) * 0.6f;
				const float jy = static_cast<float>(cy) + 0.5f + (Hash3(cx, cy + 23, cz) - 0.5f) * 0.6f;
				const float jz = static_cast<float>(cz) + 0.5f + (Hash3(cx, cy, cz + 37) - 0.5f) * 0.6f;
				const float dist = Length(Vec3f(qx - jx, qy - jy, qz - jz));
				const float mag = (h - 0.986f) / 0.014f;
				const float star = SmoothStep(0.30f, 0.04f, dist) * mag * s.night * elev_fade;
				col += Vec3f(0.80f, 0.87f, 1.0f) * (star * 0.85f);
			}
		}

		// Moon disk + crater mottle + atmospheric halo
		const float md = std::max(Dot(d, s.moon_dir), 0.0f);
		const float moon_vis = SmoothStep(-0.04f, 0.04f, s.moon_dir.y) * s.night;
		const float mottle = 0.68f + 0.32f * Fbm2(d.x * 260.0f + 2.0f, d.y * 260.0f + 5.0f, 3);
		const float disk = SmoothStep(0.99942f, 0.99962f, md);
		col = Mix(col, Vec3f(0.96f, 0.94f, 0.86f) * (0.98f * mottle), disk * moon_vis);
		col += Vec3f(0.50f, 0.64f, 0.92f) * (moon_vis * (0.14f * std::pow(md, 260.0f) + 0.06f * std::pow(md, 20.0f)));
	}

	// Self-shadowed drifting cumulus cloud deck projected onto the curved sky dome (always behind alpine peaks)
	if (d.y > 0.015f) {
		const float inv_h = 1.0f / (d.y + 0.16f);
		const float cu = d.x * inv_h * 0.72f + s.cloud_time * 0.008f + s.seed * 0.37f;
		const float cv = d.z * inv_h * 0.72f + s.seed * 0.21f;
		const float n = Fbm2(cu, cv, 5);
		// Slight offset toward the sun for directional sunlit tops & cool shadowed bellies
		const float n_sun = Fbm2(cu + s.sun_dir.x * 0.09f, cv + s.sun_dir.z * 0.09f, 4);
		const float density = SmoothStep(0.49f, 0.72f, n);
		const float horizon_fade = SmoothStep(0.015f, 0.16f, d.y);
		// Let clouds drift softly across the sun without hiding its smiling face
		const float cov = density * horizon_fade * 0.92f * Mix(1.0f, 0.32f, cute_sun_mask);
		if (cov > 0.001f) {
			const float lit = Saturate(0.55f + (n - n_sun) * 3.4f);
			// Warm silver lining when clouds pass near the sun
			const float silver_dot = (s.sun_sphere.w > 1.0f)
				? std::max(Dot(d, SafeNormalize(Vec3f(s.sun_sphere.x, s.sun_sphere.y, s.sun_sphere.z), s.sun_dir)), 0.0f)
				: sd;
			const float silver = std::pow(silver_dot, 10.0f) * sun_vis * (1.0f - density * 0.55f);
			const Vec3f shadow_tint = Mix(s.zenith * 0.70f + s.horizon * 0.30f, s.cloud_color * 0.58f, 0.55f);
			Vec3f ccol = Mix(shadow_tint, s.cloud_color * 1.06f, lit);
			ccol += s.sun_tint * (silver * 0.55f);
			ccol = Mix(s.horizon, ccol, SmoothStep(0.02f, 0.24f, d.y));
			col = Mix(col, ccol, cov);
		}
	}
	return col;
}

Vec3d EvalSunCylinderUnit(float hours) {
	hours = std::fmod(hours, 24.0f);
	if (hours < 0.0f) hours += 24.0f;
	constexpr double kPi = 3.14159265358979323846;
	constexpr double kHalfAngle = kSunOrbitHalfAngleDeg * kPi / 180.0;
	const double th = (static_cast<double>(hours) - 6.0) / 12.0 * kPi;
	const double phi = kHalfAngle * std::sin(th);
	const double x_over_r = -kHalfAngle * std::cos(th);
	return Vec3d(x_over_r, std::sin(phi), -std::cos(phi));
}

} // namespace

// =====================================================================================

Vec3f ComputeSunDirection(float hours) {
	return SafeNormalize(Vec3f(EvalSunCylinderUnit(hours)), Vec3f(0.0f, 0.0f, -1.0f));
}

Vec3d ComputeVirtualSunPosition(const Vec3d& sun_pos_1au, const Vec3d& cam_pos, const Vec3d& target_pos) {
	const Vec3d u_sun = SafeNormalize(sun_pos_1au - cam_pos, Vec3d(0.0, 0.0, -1.0));
	const double target_dist = Length(target_pos - cam_pos);
	const double d_eff = std::max(kSunLookMinDistMeters, kSunLookDistScale * target_dist);
	return cam_pos + u_sun * d_eff;
}

Vec3d ComputeSunPositionD(float surface_y, float hours) {
	const Vec3d cyl = EvalSunCylinderUnit(hours);
	const double sea_y = static_cast<double>(surface_y + kSeaLevelOffset);
	const double r_earth = static_cast<double>(kOceanCylinderRadius);
	// Exact concentric orbit around Earth cylinder center at fixed distance H_sun = 1 AU from ocean surface.
	return Vec3d(
		cyl.x * kSunOrbitRadiusMeters,
		(sea_y - r_earth) + cyl.y * kSunOrbitRadiusMeters,
		cyl.z * kSunOrbitRadiusMeters);
}

Vec3f ComputeSunPosition(float surface_y, float hours) {
	return Vec3f(ComputeSunPositionD(surface_y, hours));
}

float CloudSeedFromWorldSeed(uint64_t world_seed) {
	const uint32_t lo = static_cast<uint32_t>(world_seed);
	const uint32_t hi = static_cast<uint32_t>(world_seed >> 32);
	const uint32_t h = Pcg(lo ^ Pcg(hi + 0x9E3779B9u));
	return static_cast<float>(h & 0x00FFFFFFu) * (1024.0f / 16777216.0f);
}

float TerrainHeight(const SkyState& s, double x, double z) {
	return EvalTerrainHeightRaw(static_cast<double>(s.surface_y), static_cast<double>(s.ground_far_z), s.terrain_seed, x, z);
}

bool IntersectCurvedOcean(const SkyState& s, const Vec3f& o, const Vec3f& d, float max_t, float& out_t, bool& out_curved) {
	out_t = max_t;
	out_curved = false;
	if (!s.enabled) return false;

	// Unified real-scale horizontal Earth-radius cylinder (R = 6,371 km, axis parallel to X,
	// zenith tangent at y = sea_y, z = 0). Algebraically cancelled form eliminates R^2 loss!
	const float sea_y = s.surface_y + kSeaLevelOffset;
	const float R = kOceanCylinderRadius;
	const float h = o.y - sea_y;
	const float a = d.y * d.y + d.z * d.z;
	if (a <= 1e-10f) return false;

	const float b = R * d.y + (h * d.y + o.z * d.z);
	const float c = o.z * o.z + 2.0f * R * h + h * h;
	const float disc = b * b - a * c;
	if (disc < 0.0f) return false;

	const float sq = std::sqrt(disc);
	const float t0 = (-b - sq) / a;
	const float t1 = (-b + sq) / a;
	if (t0 > 1e-3f && t0 < max_t && (o.z + d.z * t0) <= s.ground_far_z) {
		out_t = t0;
		out_curved = true;
		return true;
	}
	if (t1 > 1e-3f && t1 < max_t && (o.z + d.z * t1) <= s.ground_far_z) {
		out_t = t1;
		out_curved = true;
		return true;
	}
	return false;
}

void UpdateTimeOfDay(SkyState& s, float hours) {
	hours = std::fmod(hours, 24.0f);
	if (hours < 0.0f) hours += 24.0f;
	s.time_of_day = hours;

	struct Key {
		float h;
		Vec3f zenith, horizon, sun_direct, sun_tint, ambient, cloud;
	};
	const Key kNight{ 0.0f,
		{ 0.014f, 0.026f, 0.072f }, { 0.048f, 0.076f, 0.148f }, { 0.0f, 0.0f, 0.0f },
		{ 0.0f, 0.0f, 0.0f }, { 0.20f, 0.24f, 0.38f }, { 0.09f, 0.12f, 0.20f } };
	static const Key keys[] = {
		kNight,
		{ 4.6f,  kNight.zenith, kNight.horizon, kNight.sun_direct, kNight.sun_tint, kNight.ambient, kNight.cloud },
		// Crisp rose-lavender dawn (distinct from amber sunset)
		{ 5.5f,  { 0.08f, 0.10f, 0.26f }, { 0.55f, 0.36f, 0.44f }, { 0.0f, 0.0f, 0.0f },
		         { 0.65f, 0.35f, 0.32f }, { 0.32f, 0.30f, 0.42f }, { 0.58f, 0.42f, 0.48f } },
		{ 6.4f,  { 0.20f, 0.36f, 0.68f }, { 0.98f, 0.72f, 0.62f }, { 0.80f, 0.56f, 0.38f },
		         { 1.0f, 0.72f, 0.50f }, { 0.50f, 0.48f, 0.56f }, { 1.0f, 0.84f, 0.78f } },
		{ 8.5f,  { 0.20f, 0.47f, 0.86f }, { 0.70f, 0.85f, 0.97f }, { 0.94f, 0.89f, 0.78f },
		         { 1.0f, 0.92f, 0.76f }, { 0.64f, 0.68f, 0.78f }, { 0.98f, 0.98f, 1.0f } },
		{ 12.0f, { 0.15f, 0.42f, 0.88f }, { 0.64f, 0.82f, 0.98f }, { 1.0f, 0.97f, 0.92f },
		         { 1.0f, 0.96f, 0.86f }, { 0.68f, 0.72f, 0.82f }, { 1.0f, 1.0f, 1.0f } },
		{ 15.5f, { 0.18f, 0.41f, 0.82f }, { 0.78f, 0.82f, 0.88f }, { 0.96f, 0.86f, 0.68f },
		         { 1.0f, 0.86f, 0.60f }, { 0.64f, 0.64f, 0.70f }, { 1.0f, 0.96f, 0.89f } },
		// Dramatic fiery amber-coral sunset with violet-indigo zenith
		{ 17.6f, { 0.20f, 0.20f, 0.48f }, { 1.0f, 0.48f, 0.20f }, { 0.82f, 0.40f, 0.16f },
		         { 1.0f, 0.50f, 0.18f }, { 0.48f, 0.38f, 0.42f }, { 1.0f, 0.60f, 0.36f } },
		{ 18.5f, { 0.08f, 0.08f, 0.25f }, { 0.52f, 0.22f, 0.28f }, { 0.0f, 0.0f, 0.0f },
		         { 0.45f, 0.16f, 0.12f }, { 0.30f, 0.26f, 0.38f }, { 0.42f, 0.22f, 0.28f } },
		{ 19.6f, kNight.zenith, kNight.horizon, kNight.sun_direct, kNight.sun_tint, kNight.ambient, kNight.cloud },
		{ 24.0f, kNight.zenith, kNight.horizon, kNight.sun_direct, kNight.sun_tint, kNight.ambient, kNight.cloud },
	};
	constexpr size_t kKeyCount = sizeof(keys) / sizeof(keys[0]);
	size_t k = 0;
	while (k + 2 < kKeyCount && hours >= keys[k + 1].h) ++k;
	const Key& a = keys[k];
	const Key& b = keys[k + 1];
	const float t = SmoothStep(0.0f, 1.0f, Saturate((hours - a.h) / std::max(b.h - a.h, 1e-4f)));

	s.zenith = Mix(a.zenith, b.zenith, t);
	s.horizon = Mix(a.horizon, b.horizon, t);
	s.sun_tint = Mix(a.sun_tint, b.sun_tint, t);
	s.ambient = Mix(a.ambient, b.ambient, t);
	s.cloud_color = Mix(a.cloud, b.cloud, t);

	// Sun arcs left (east, -X) -> overhead -> right (west, +X), tilted toward the camera (+Z) so
	// station facades are front-lit and their shadows fall back onto the rear ground plane.
	constexpr float kPi = 3.14159265358979f;
	const float th = (hours - 6.0f) / 12.0f * kPi;
	const float s_sin = std::sin(th);
	const float s_cos = std::cos(th);
	s.sun_dir = SafeNormalize(Vec3f(-s_cos, s_sin, 0.32f), Vec3f(0.0f, 1.0f, 0.0f));
	s.sun_color = Mix(a.sun_direct, b.sun_direct, t) * SmoothStep(-0.02f, 0.08f, s.sun_dir.y);

	// Cute 3D sun orbits concentrically at fixed 1 AU from Earth's surface (constant radius w=100 in GPU units),
	// following a symmetric 1:1 circle bent parallel on the cylinder (-14.5..+14.5 deg) for 50/50 day/night.
	const Vec3d sun_cyl = EvalSunCylinderUnit(hours);
	constexpr float kEarthInGpuUnits = (kOceanCylinderRadius / static_cast<float>(kSunRadiusMeters)) * kSunGpuRadius;
	s.sun_sphere = Vec4f(
		static_cast<float>(sun_cyl.x) * kSunOrbitInGpuUnits,
		static_cast<float>(sun_cyl.y) * kSunOrbitInGpuUnits - kEarthInGpuUnits,
		static_cast<float>(sun_cyl.z) * kSunOrbitInGpuUnits,
		kSunGpuRadius);

	// Moon rises at 18:00, sets at 06:00, framed gracefully in the upper sky behind the landscape.
	const float mh = std::fmod(hours + 12.0f, 24.0f);
	const float tm = (mh - 6.0f) / 12.0f * kPi;
	s.moon_dir = SafeNormalize(Vec3f(-0.55f * std::cos(tm), 0.21f * std::sin(tm), -0.95f), Vec3f(0.0f, 0.20f, -1.0f));
	s.moon_color = Vec3f(0.11f, 0.15f, 0.26f) * SmoothStep(-0.02f, 0.05f, s.moon_dir.y);

	s.night = (hours < 12.0f) ? (1.0f - SmoothStep(4.9f, 6.1f, hours)) : SmoothStep(18.2f, 19.6f, hours);
}

float Daylight(const SkyState& s) {
	if (!s.enabled) return 1.0f;
	return Saturate(std::max({ s.sun_color.x, s.sun_color.y, s.sun_color.z }));
}

float SurfaceFactor(const SkyState& s, const Vec3f& p) {
	if (p.z < s.slab_back_z - 0.5f) return 1.0f;
	return SmoothStep(s.surface_y - 9.0f, s.surface_y + 0.5f, p.y);
}

Vec3f AmbientScale(const SkyState& s, const Vec3f& p) {
	if (!s.enabled) return Vec3f(1.0f);
	return Mix(Vec3f(1.0f), s.ambient, SurfaceFactor(s, p));
}

bool SunReaches(const SkyState& s, const Vec3f& p) {
	if (!s.enabled) return false;
	if (p.z < s.slab_back_z - 0.5f) return true;
	return p.y >= s.surface_y - 0.35f;
}

Vec3f ApplyAerialHaze(const SkyState& s, const Vec3f& col, float dist) {
	const float fog = 1.0f - std::exp(-dist * 0.00072f);
	return Mix(col, s.horizon, fog);
}

Vec3f Backdrop(const SkyState& s, const Vec3f& o, const Vec3f& d) {
	float ocean_t = FLT_MAX;
	bool ocean_curved = false;
	if (IntersectCurvedOcean(s, o, d, FLT_MAX, ocean_t, ocean_curved)) {
		return ShadeCurvedOcean(s, o, d, o + d * ocean_t, ocean_t, ocean_curved);
	}
	return SkyDomeColor(s, o, d);
}

void TriggerSkyEvent(SkyEventController& ev, SkyEventKind kind, float surface_y, float sun_x, uint32_t& rng_state,
	float anchor_x) {
	auto next_unit = [&]() -> float {
		rng_state = Pcg(rng_state + 0x9E3779B9u);
		return static_cast<float>(rng_state) * (1.0f / 4294967296.0f);
	};
	ev.kind = static_cast<int>(kind);
	ev.age = 0.0f;
	ev.reaction_notified = false;
	ev.seed = 1.0f + 10.0f * next_unit();
	// Stage spectacle in open sky opposite the sun around the viewport anchor_x
	const float side = (sun_x >= 0.0f) ? -1.0f : 1.0f;

	switch (kind) {
	case SkyEventKind::Rocket:
		ev.duration = 6.5f;
		ev.start_pos = Vec3f(anchor_x + side * (340.0f + 140.0f * next_unit()), surface_y + 115.0f, -1600.0f);
		ev.end_pos   = Vec3f(ev.start_pos.x - side * (160.0f + 80.0f * next_unit()), surface_y + 520.0f, -1600.0f);
		break;
	case SkyEventKind::Fireworks:
		ev.duration = 4.6f;
		ev.end_pos   = Vec3f(anchor_x + side * (300.0f + 120.0f * next_unit()), surface_y + 315.0f + 40.0f * next_unit(), -1500.0f);
		ev.start_pos = Vec3f(ev.end_pos.x + (next_unit() * 2.0f - 1.0f) * 60.0f, surface_y + 85.0f, -1500.0f);
		break;
	case SkyEventKind::Meteor:
		ev.duration = 2.6f;
		ev.start_pos = Vec3f(anchor_x + side * (680.0f + 140.0f * next_unit()), surface_y + 560.0f, -1800.0f);
		ev.end_pos   = Vec3f(anchor_x + side * (110.0f + 90.0f * next_unit()), surface_y + 260.0f, -1800.0f);
		break;
	case SkyEventKind::None:
		ev.duration = 0.0f;
		break;
	}
}

void UpdateSkyEvent(SkyEventController& ev, float dt, float surface_y, float sun_x, uint32_t& rng_state,
	bool& out_just_happened, float anchor_x) {
	out_just_happened = false;
	auto next_unit = [&]() -> float {
		rng_state = Pcg(rng_state + 0x9E3779B9u);
		return static_cast<float>(rng_state) * (1.0f / 4294967296.0f);
	};
	const float step = std::clamp(dt, 0.0f, 0.1f);
	if (ev.kind == static_cast<int>(SkyEventKind::None)) {
		ev.cooldown -= step;
		if (ev.cooldown <= 0.0f) {
			const int pick = 1 + static_cast<int>(next_unit() * 3.0f) % 3;
			TriggerSkyEvent(ev, static_cast<SkyEventKind>(pick), surface_y, sun_x, rng_state, anchor_x);
			ev.cooldown = 16.0f + 18.0f * next_unit();
		}
		return;
	}
	ev.age += step;
	const float u = (ev.duration > 1e-4f) ? (ev.age / ev.duration) : 1.0f;
	if (!ev.reaction_notified) {
		if (ev.kind == static_cast<int>(SkyEventKind::Fireworks)) {
			if (u >= 0.35f) { ev.reaction_notified = true; out_just_happened = true; }
		} else if (u >= 0.04f) {
			ev.reaction_notified = true;
			out_just_happened = true;
		}
	}
	if (ev.age >= ev.duration) {
		ev.kind = static_cast<int>(SkyEventKind::None);
		ev.age = 0.0f;
		ev.duration = 0.0f;
		ev.reaction_notified = false;
	}
}

void SyncSkyEventToSky(const SkyEventController& ev, SkyState& s, Vec3f* out_target_pos) {
	if (ev.kind == static_cast<int>(SkyEventKind::None) || ev.duration <= 1e-4f) {
		s.sky_event_a = Vec4f(0.0f, 0.0f, -1600.0f, 0.0f);
		s.sky_event_b = Vec4f(0.0f, 1.0f, 0.0f, 0.0f);
		if (out_target_pos) *out_target_pos = Vec3f(0.0f);
		return;
	}
	const float u = std::clamp(ev.age / ev.duration, 0.0f, 1.0f);
	const float dx = ev.end_pos.x - ev.start_pos.x;
	const float dy = ev.end_pos.y - ev.start_pos.y;
	if (ev.kind == static_cast<int>(SkyEventKind::Fireworks)) {
		s.sky_event_a = Vec4f(ev.end_pos.x, ev.end_pos.y, ev.end_pos.z, u);
		s.sky_event_b = Vec4f(dx, dy, 2.0f, ev.seed);
		if (out_target_pos) {
			const float au = std::clamp(u / 0.35f, 0.0f, 1.0f);
			*out_target_pos = Vec3f(ev.start_pos.x + dx * au, ev.start_pos.y + dy * au, ev.end_pos.z);
		}
	} else {
		const Vec3f head = ev.start_pos + (ev.end_pos - ev.start_pos) * u;
		s.sky_event_a = Vec4f(head.x, head.y, head.z, u);
		s.sky_event_b = Vec4f(dx, dy, static_cast<float>(ev.kind), ev.seed);
		if (out_target_pos) *out_target_pos = head;
	}
}

void UpdateCuteSun(CuteSunController& ctrl, float dt, const CuteSunInputs& in, uint32_t& rng_state) {
	auto next_unit = [&]() -> float {
		rng_state = Pcg(rng_state + 0x9E3779B9u);
		return static_cast<float>(rng_state) * (1.0f / 4294967296.0f);
	};

	const float step = std::clamp(dt, 0.0f, 0.1f);
	ctrl.anim_time += step;
	ctrl.mode_timer -= step;
	ctrl.blink_timer -= step;
	ctrl.reaction_elapsed += step;
	ctrl.react_cooldown = std::max(0.0f, ctrl.react_cooldown - step);
	if (ctrl.blink_phase > 0.0f) ctrl.blink_phase = std::max(0.0f, ctrl.blink_phase - step);

	auto schedule = [&](int mode, float delay, float duration, int target_kind, bool priority) {
		const bool idle_ok = (ctrl.mode == static_cast<int>(CuteSunMode::IdleSmile)) ||
		                     (ctrl.mode == static_cast<int>(CuteSunMode::LookAround)) ||
		                     (ctrl.mode == static_cast<int>(CuteSunMode::Sleepy));
		if (priority || (!ctrl.has_pending && idle_ok)) {
			ctrl.has_pending = true;
			ctrl.pending_delay = delay;
			ctrl.pending_mode = mode;
			ctrl.pending_duration = duration;
			ctrl.pending_target_kind = target_kind;
			ctrl.tilt_sign = (next_unit() < 0.5f) ? -1.0f : 1.0f;
		}
	};

	// Natural blinking every 2.6..5.2 s
	if (ctrl.blink_timer <= 0.0f) {
		ctrl.blink_phase = 0.18f;
		ctrl.blink_timer = 2.6f + 2.6f * next_unit();
	}

	// Track time-of-day scrub (fast '[' / ']' or web slider drag)
	float time_delta_h = 0.0f;
	if (ctrl.prev_time_of_day >= 0.0f) {
		time_delta_h = in.time_of_day - ctrl.prev_time_of_day;
		if (time_delta_h > 12.0f) time_delta_h -= 24.0f;
		if (time_delta_h < -12.0f) time_delta_h += 24.0f;
	}
	ctrl.prev_time_of_day = in.time_of_day;
	if (step > 1e-4f && std::abs(time_delta_h) > 1.2f * step && ctrl.react_cooldown <= 0.0f) {
		schedule(static_cast<int>(CuteSunMode::SurprisedOoh), 0.15f, 1.4f, 0, true);
		ctrl.react_cooldown = 1.8f;
	}

	// Track underground duration for "Welcome Back!" emerge greeting
	const bool emerged_from_deep = (ctrl.underground_time > 4.0f) && (in.pod_pos.y > in.surface_y - 1.0f);
	if (in.pod_pos.y < in.surface_y - 10.0f) ctrl.underground_time += step;
	else if (in.pod_pos.y > in.surface_y - 1.0f) ctrl.underground_time = 0.0f;

	// 1. Distant sky spectacle (Rocket Launch, Fireworks, Meteor) — high-priority delayed look-at!
	if (in.sky_event_just_happened) {
		ctrl.active_event_kind = in.sky_event_kind;
		if (in.sky_event_kind == static_cast<int>(SkyEventKind::Rocket)) {
			schedule(static_cast<int>(CuteSunMode::CuriousTilt), 0.55f, 4.6f, 2, true);
		} else if (in.sky_event_kind == static_cast<int>(SkyEventKind::Fireworks)) {
			schedule(static_cast<int>(CuteSunMode::SurprisedOoh), 0.40f, 3.2f, 2, true);
		} else if (in.sky_event_kind == static_cast<int>(SkyEventKind::Meteor)) {
			schedule(static_cast<int>(CuteSunMode::SurprisedOoh), 0.30f, 2.3f, 2, true);
		}
	}
	// Firework awe transitions smoothly into joyful '^ ^' happy squint mid-bloom!
	if (ctrl.target_kind == 2 && ctrl.active_event_kind == static_cast<int>(SkyEventKind::Fireworks) &&
	    ctrl.mode == static_cast<int>(CuteSunMode::SurprisedOoh) && ctrl.reaction_elapsed > 1.25f) {
		ctrl.mode = static_cast<int>(CuteSunMode::HappySquint);
	}
	// Rocket curiosity shifts into wide-eyed wonder as it climbs high
	if (ctrl.target_kind == 2 && ctrl.active_event_kind == static_cast<int>(SkyEventKind::Rocket) &&
	    ctrl.mode == static_cast<int>(CuteSunMode::CuriousTilt) && ctrl.reaction_elapsed > 1.8f) {
		ctrl.mode = static_cast<int>(CuteSunMode::SurprisedOoh);
	}

	// 2. Pod-triggered reactions (all use natural 0.25..0.45 s reaction delays)
	if (in.pod_hard_impact > 12.0f && in.pod_pos.y > in.surface_y - 4.0f && ctrl.react_cooldown <= 0.0f) {
		schedule(static_cast<int>(CuteSunMode::Wince), 0.25f, 1.9f, 1, true);
		ctrl.react_cooldown = 3.0f;
	} else if (emerged_from_deep) {
		const int greet = (next_unit() < 0.5f)
			? static_cast<int>(CuteSunMode::PlayfulWink)
			: static_cast<int>(CuteSunMode::HappySquint);
		schedule(greet, 0.45f, 2.6f, 1, true);
		ctrl.react_cooldown = 3.5f;
	} else {
		const bool excited = (in.pod_pos.y > in.surface_y + 4.5f) ||
		                     (Length(in.pod_vel) > 6.5f) ||
		                     in.pod_digging_surface;
		if (excited && ctrl.react_cooldown <= 0.0f && !ctrl.has_pending &&
		    (ctrl.mode == static_cast<int>(CuteSunMode::IdleSmile) || ctrl.mode == static_cast<int>(CuteSunMode::LookAround))) {
			const int pick = (next_unit() < 0.55f)
				? static_cast<int>(CuteSunMode::SurprisedOoh)
				: static_cast<int>(CuteSunMode::CuriousTilt);
			schedule(pick, 0.40f, 2.5f + 1.0f * next_unit(), 1, false);
			ctrl.react_cooldown = 3.5f;
		}
	}

	// Fire delayed reaction once its notice timer expires
	if (ctrl.has_pending) {
		ctrl.pending_delay -= step;
		if (ctrl.pending_delay <= 0.0f) {
			ctrl.has_pending = false;
			ctrl.mode = ctrl.pending_mode;
			ctrl.mode_timer = ctrl.pending_duration;
			ctrl.target_kind = ctrl.pending_target_kind;
			ctrl.reacting_to_pod = (ctrl.target_kind == 1);
			ctrl.reaction_elapsed = 0.0f;
			ctrl.look_x = (next_unit() * 2.0f - 1.0f) * 0.85f;
			ctrl.look_y = (next_unit() * 2.0f - 1.0f) * 0.55f;
		}
	}

	// Cozy dawn/sunset window
	const bool is_cozy_hour = (in.time_of_day >= 5.6f && in.time_of_day <= 6.5f) ||
	                          (in.time_of_day >= 17.2f && in.time_of_day <= 18.3f);

	// Random spontaneous ambient reaction state machine (does NOT track pod)
	if (!ctrl.has_pending && ctrl.mode_timer <= 0.0f) {
		ctrl.target_kind = 0;
		ctrl.reacting_to_pod = false;
		ctrl.active_event_kind = 0;
		if (ctrl.mode != static_cast<int>(CuteSunMode::IdleSmile)) {
			ctrl.mode = static_cast<int>(CuteSunMode::IdleSmile);
			ctrl.mode_timer = 2.6f + 2.6f * next_unit();
		} else {
			if (is_cozy_hour && next_unit() < 0.35f) {
				ctrl.mode = static_cast<int>(CuteSunMode::Sleepy);
			} else {
				// Pick among CuriousTilt, PlayfulWink, HappySquint, LookAround, SurprisedOoh, Wince (cloud sneeze!)
				ctrl.mode = 1 + static_cast<int>(next_unit() * 6.0f) % 6;
			}
			ctrl.tilt_sign = (next_unit() < 0.5f) ? -1.0f : 1.0f;
			ctrl.look_x = (next_unit() * 2.0f - 1.0f) * 0.85f;
			ctrl.look_y = (next_unit() * 2.0f - 1.0f) * 0.55f;
			ctrl.mode_timer = 1.7f + 1.7f * next_unit();
		}
	}

	// Calm ambient baseline (independent of pod/event unless actively reacting)
	float t_gx = 0.0f;
	float t_gy = -0.05f;
	float t_yaw = 0.04f * std::sin(ctrl.anim_time * 0.35f);
	float t_pitch = 0.02f * std::sin(ctrl.anim_time * 0.25f);
	float t_roll = 0.04f * std::sin(ctrl.anim_time * 0.7f);
	float t_bl = is_cozy_hour ? 0.30f : 0.0f;
	float t_br = is_cozy_hour ? 0.30f : 0.0f;
	float t_smile = 0.15f;
	float t_mo = 0.0f;
	float t_brow = 0.0f;
	float t_blush = is_cozy_hour ? 0.42f : 0.15f;

	switch (static_cast<CuteSunMode>(ctrl.mode)) {
	case CuteSunMode::IdleSmile:
		break;
	case CuteSunMode::CuriousTilt:
		t_roll = 0.24f * ctrl.tilt_sign;
		t_yaw = 0.12f * ctrl.tilt_sign;
		t_smile = 0.0f;
		t_mo = 0.62f;
		t_brow = 0.90f * ctrl.tilt_sign;
		t_blush = 0.45f;
		break;
	case CuteSunMode::PlayfulWink:
		t_roll = -0.14f * ctrl.tilt_sign;
		t_bl = (ctrl.tilt_sign > 0.0f) ? -1.0f : 0.0f;
		t_br = (ctrl.tilt_sign > 0.0f) ? 0.0f : -1.0f;
		t_smile = 0.85f;
		t_blush = 0.85f;
		break;
	case CuteSunMode::HappySquint:
		t_roll = 0.08f * std::sin(ctrl.anim_time * 3.0f);
		t_pitch = 0.08f;
		t_bl = -1.0f;
		t_br = -1.0f;
		t_smile = 1.0f;
		t_blush = 1.0f;
		break;
	case CuteSunMode::LookAround:
		t_gx = ctrl.look_x;
		t_gy = ctrl.look_y;
		t_yaw = ctrl.look_x * 0.26f;
		t_pitch = ctrl.look_y * 0.16f;
		t_roll = 0.10f * ctrl.tilt_sign;
		t_brow = -0.55f;
		t_smile = 0.0f;
		break;
	case CuteSunMode::SurprisedOoh:
		t_pitch = 0.12f;
		t_roll = 0.08f * ctrl.tilt_sign;
		t_smile = 0.0f;
		t_mo = 1.0f;
		t_brow = -1.0f;
		t_blush = 0.70f;
		break;
	case CuteSunMode::Wince:
		// Squeezed '> <' eyes + tiny 'o' mouth + head tilt & ray puff (crash wince / sunny sneeze!)
		t_pitch = (ctrl.target_kind == 1) ? -0.05f : 0.14f;
		t_roll = 0.16f * ctrl.tilt_sign;
		t_bl = 1.95f;
		t_br = 1.95f;
		t_smile = 0.0f;
		t_mo = 0.65f;
		t_brow = -0.8f;
		t_blush = 0.95f;
		break;
	case CuteSunMode::Sleepy:
		// Cozy half-lidded yawn / doze
		t_pitch = -0.08f + 0.04f * std::sin(ctrl.anim_time * 1.4f);
		t_roll = 0.12f * std::sin(ctrl.anim_time * 0.6f);
		t_bl = 0.68f;
		t_br = 0.68f;
		t_smile = 0.0f;
		t_mo = 0.80f;
		t_brow = -0.25f;
		t_blush = 0.55f;
		break;
	}

	// Turn face toward active look-at target using a screen-consistent virtual sun position
	// along the camera->sun ray (unifies pod tracking and distant sky spectacles).
	if (ctrl.target_kind == 1 || (ctrl.target_kind == 2 && in.sky_event_active)) {
		const Vec3d cam_d = in.has_cam_pos ? Vec3d(in.cam_pos) : (Vec3d(in.pod_pos) + Vec3d(0.0, 0.0, 47.434));
		const Vec3d target_d = (ctrl.target_kind == 1) ? Vec3d(in.pod_pos) : Vec3d(in.sky_event_pos);
		const Vec3d sun_eff = ComputeVirtualSunPosition(in.sun_pos, cam_d, target_d);
		const Vec3d to_tgt = SafeNormalize(target_d - sun_eff, Vec3d(0.0, 0.0, 1.0));
		t_yaw   = std::clamp(static_cast<float>(std::atan2(to_tgt.x, std::max(to_tgt.z, 1e-4))), -kSunLookMaxYawRad, kSunLookMaxYawRad);
		t_pitch = std::clamp(static_cast<float>(std::asin(std::clamp(to_tgt.y, -0.95, 0.95))), kSunLookMinPitchRad, kSunLookMaxPitchRad);
		const float eye_gain = (ctrl.target_kind == 2) ? 2.8f : 2.5f;
		t_gx    = std::clamp((t_yaw - ctrl.yaw) * eye_gain, -0.82f, 0.82f);
		t_gy    = std::clamp((t_pitch - ctrl.pitch) * eye_gain, -0.65f, 0.65f);
	}

	// Overlay natural blink on open eyes (never overrides happy '^' or wince '> <')
	if (ctrl.blink_phase > 0.0f) {
		const float u = 1.0f - (ctrl.blink_phase / 0.18f);
		const float b_amt = std::sin(u * 3.14159265f);
		if (t_bl >= 0.0f && t_bl < 1.0f) t_bl = std::max(t_bl, b_amt);
		if (t_br >= 0.0f && t_br < 1.0f) t_br = std::max(t_br, b_amt);
	}

	const float k_pose = 1.0f - std::exp(-step * 5.0f);
	const float k_eye  = 1.0f - std::exp(-step * 18.0f);
	const float k_face = 1.0f - std::exp(-step * 9.0f);
	ctrl.yaw         = Mix(ctrl.yaw, t_yaw, k_pose);
	ctrl.pitch       = Mix(ctrl.pitch, t_pitch, k_pose);
	ctrl.roll        = Mix(ctrl.roll, t_roll, k_pose);
	ctrl.gaze_x      = Mix(ctrl.gaze_x, t_gx, k_eye);
	ctrl.gaze_y      = Mix(ctrl.gaze_y, t_gy, k_eye);
	ctrl.blink_l     = Mix(ctrl.blink_l, t_bl, k_eye);
	ctrl.blink_r     = Mix(ctrl.blink_r, t_br, k_eye);
	ctrl.mouth_smile = Mix(ctrl.mouth_smile, t_smile, k_face);
	ctrl.mouth_o     = Mix(ctrl.mouth_o, t_mo, k_face);
	ctrl.brow_asym   = Mix(ctrl.brow_asym, t_brow, k_face);
	ctrl.blush_perk  = Mix(ctrl.blush_perk, t_blush, k_face);
}

void SyncCuteSunToSky(const CuteSunController& ctrl, SkyState& s) {
	s.sun_pose = Vec4f(ctrl.yaw, ctrl.pitch, ctrl.roll, ctrl.anim_time);
	s.sun_eyes = Vec4f(ctrl.gaze_x, ctrl.gaze_y, ctrl.blink_l, ctrl.blink_r);
	s.sun_face = Vec4f(ctrl.mouth_smile, ctrl.mouth_o, ctrl.brow_asym, ctrl.blush_perk);
}

void ApplyCuteSunPreset(SkyState& s, int preset_id) {
	switch (static_cast<CuteSunMode>(std::clamp(preset_id, 0, 7))) {
	case CuteSunMode::IdleSmile:
		s.sun_pose = Vec4f(0.0f, 0.0f, 0.0f, 0.5f);
		s.sun_eyes = Vec4f(0.0f, -0.1f, 0.0f, 0.0f);
		s.sun_face = Vec4f(0.42f, 0.0f, 0.0f, 0.35f);
		break;
	case CuteSunMode::CuriousTilt:
		s.sun_pose = Vec4f(0.10f, 0.04f, 0.24f, 1.2f);
		s.sun_eyes = Vec4f(0.35f, -0.25f, 0.0f, 0.0f);
		s.sun_face = Vec4f(0.0f, 0.62f, 0.95f, 0.50f);
		break;
	case CuteSunMode::PlayfulWink:
		s.sun_pose = Vec4f(-0.06f, 0.02f, -0.14f, 2.0f);
		s.sun_eyes = Vec4f(0.0f, -0.05f, -1.0f, 0.0f);
		s.sun_face = Vec4f(0.90f, 0.0f, 0.0f, 0.90f);
		break;
	case CuteSunMode::HappySquint:
		s.sun_pose = Vec4f(0.0f, 0.06f, 0.06f, 2.6f);
		s.sun_eyes = Vec4f(0.0f, 0.0f, -1.0f, -1.0f);
		s.sun_face = Vec4f(1.0f, 0.0f, -0.35f, 1.0f);
		break;
	case CuteSunMode::LookAround:
		s.sun_pose = Vec4f(-0.22f, 0.10f, 0.10f, 3.1f);
		s.sun_eyes = Vec4f(-0.75f, 0.30f, 0.0f, 0.0f);
		s.sun_face = Vec4f(0.0f, 0.0f, -0.55f, 0.20f);
		break;
	case CuteSunMode::SurprisedOoh:
		s.sun_pose = Vec4f(0.0f, 0.10f, 0.06f, 3.8f);
		s.sun_eyes = Vec4f(0.0f, 0.15f, 0.0f, 0.0f);
		s.sun_face = Vec4f(0.0f, 1.0f, -1.0f, 0.72f);
		break;
	case CuteSunMode::Wince:
		s.sun_pose = Vec4f(0.0f, 0.10f, 0.16f, 4.2f);
		s.sun_eyes = Vec4f(0.0f, 0.0f, 1.95f, 1.95f);
		s.sun_face = Vec4f(0.0f, 0.65f, -0.80f, 0.95f);
		break;
	case CuteSunMode::Sleepy:
		s.sun_pose = Vec4f(0.0f, -0.06f, 0.10f, 4.8f);
		s.sun_eyes = Vec4f(0.0f, -0.15f, 0.68f, 0.68f);
		s.sun_face = Vec4f(0.0f, 0.80f, -0.25f, 0.55f);
		break;
	}
}

} // namespace sky
} // namespace dg4
