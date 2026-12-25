#include "world/terrain/far_landscape_mesh.hpp"

#include "core/log.hpp"
#include "render/sky_model.hpp"

#include <algorithm>
#include <atomic>
#ifndef __wasm__
#include <chrono>
#endif
#include <cmath>
#include <cstdint>
#include <cstdio>
#ifndef __wasm__
#include <thread>
#endif

namespace dg4 {
namespace {

constexpr int kColsPerChunk = 12;  // ~19.2 m vertex spacing over 230 m chunk width
constexpr int kShelfRows    = 3;   // [-2.5..-4.5, -4.5..-16, -16..-36]
constexpr int kTerrainRows  = 34;  // [-36..-1550] non-uniform density
constexpr int kTotalRowsZ   = kShelfRows + kTerrainRows;

// Higher horizontal texel density (~2.4 m/texel) + bilinear filtering eliminates blocky foreground squares.
constexpr int kChunkTexW = 96;
constexpr int kChunkTexH = 256;

// Padded heightfield grid for bilinearly interpolated albedo heights & exact cross-chunk normals
// (cuts TerrainHeight evaluations ~35x per chunk while keeping full-res micro-noise & surf foam).
constexpr int kHGridW = 33; // 32 intervals (power of 2 -> exact 7.1875 m step)
constexpr int kHGridH = 65; // 64 intervals (power of 2 -> exact Z step)
constexpr int kHPadW  = kHGridW + 2;
constexpr int kHPadH  = kHGridH + 2;

constexpr float kWallTileSize = 18.0f; // 3x3 grid of 6m blocks
constexpr double kMaxViewHalfX = 1600.0; // Guarantees <= 15 chunks <= 18 LRU slots in one frame

inline float Fract(float x) { return x - std::floor(x); }
inline float Mix(float a, float b, float t) { return a + (b - a) * t; }
inline Vec3f Mix(const Vec3f& a, const Vec3f& b, float t) { return a + (b - a) * t; }
inline float Saturate(float x) { return std::clamp(x, 0.0f, 1.0f); }
inline float SmoothStep(float e0, float e1, float x) {
	const float t = Saturate((x - e0) / (e1 - e0));
	return t * t * (3.0f - 2.0f * t);
}

inline uint32_t Pcg(uint32_t v) {
	const uint32_t state = v * 747796405u + 2891336453u;
	const uint32_t word = ((state >> ((state >> 28u) + 4u)) ^ state) * 277803737u;
	return (word >> 22u) ^ word;
}

// 64-bit coordinate-safe hash keyed by 64-bit world seed so biome textures never repeat or quantize at large X.
inline double Hash2D(int64_t ix, int64_t iy, uint32_t s_lo, uint32_t s_hi, uint32_t salt) {
	const uint64_t ux = static_cast<uint64_t>(ix);
	const uint64_t uy = static_cast<uint64_t>(iy);
	uint32_t h = Pcg(static_cast<uint32_t>(ux) ^ salt);
	h = Pcg(h ^ static_cast<uint32_t>(ux >> 32));
	h = Pcg(h ^ (static_cast<uint32_t>(uy) + 0x9E3779B9u));
	h = Pcg(h ^ static_cast<uint32_t>(uy >> 32));
	h = Pcg(h ^ s_lo);
	h = Pcg(h ^ s_hi);
	return static_cast<double>(h) * (1.0 / 4294967296.0);
}

float Noise2D(double x, double y, uint32_t s_lo, uint32_t s_hi, uint32_t salt) {
	const double ix_d = std::floor(x), iy_d = std::floor(y);
	const double fx = x - ix_d, fy = y - iy_d;
	const double ux = fx * fx * (3.0 - 2.0 * fx);
	const double uy = fy * fy * (3.0 - 2.0 * fy);
	const int64_t xi = static_cast<int64_t>(ix_d), yi = static_cast<int64_t>(iy_d);
	const double a = Hash2D(xi, yi, s_lo, s_hi, salt);
	const double b = Hash2D(xi + 1, yi, s_lo, s_hi, salt);
	const double c = Hash2D(xi, yi + 1, s_lo, s_hi, salt);
	const double d = Hash2D(xi + 1, yi + 1, s_lo, s_hi, salt);
	const double ab = a + (b - a) * ux;
	const double cd = c + (d - c) * ux;
	return static_cast<float>(ab + (cd - ab) * uy);
}

float Fbm2D(double x, double y, uint32_t s_lo, uint32_t s_hi, uint32_t salt, int octaves) {
	double sum = 0.0, amp = 0.5, norm = 0.0;
	for (int o = 0; o < octaves; ++o) {
		sum += amp * static_cast<double>(Noise2D(x, y, s_lo, s_hi, salt + static_cast<uint32_t>(o) * 0x1003u));
		norm += amp;
		x = x * 2.02 + 13.7;
		y = y * 2.02 + 7.3;
		amp *= 0.5;
	}
	return static_cast<float>(sum / norm);
}

inline float CurvedSeaY(float sea_y0, float z) {
	// Exact tangent-parabola match to the 6,371 km horizontal ocean cylinder over z in [0, -1050].
	return sea_y0 - (z * z) / (2.0f * sky::kOceanCylinderRadius);
}

struct ClipVert {
	Vec3d p;
	Vec3f n;
	Vec2f uv;
	float h_above_sea = 0.0f;
};

ClipVert LerpVert(const ClipVert& a, const ClipVert& b, float t) {
	ClipVert out;
	out.p = a.p + (b.p - a.p) * static_cast<double>(t);
	out.n = SafeNormalize(a.n + (b.n - a.n) * t, Vec3f(0.0f, 1.0f, 0.0f));
	out.uv = a.uv + (b.uv - a.uv) * t;
	out.h_above_sea = a.h_above_sea + (b.h_above_sea - a.h_above_sea) * t;
	return out;
}

void EmitTerrainTri(std::vector<Triangle>& out, const ClipVert& a, const ClipVert& b, const ClipVert& c, int32_t mtl_id) {
	// Ensure consistent +Y outward winding.
	const Vec3d e1 = b.p - a.p;
	const Vec3d e2 = c.p - a.p;
	const bool flip = Cross(e1, e2).y < 0.0;
	const ClipVert& v1 = flip ? c : b;
	const ClipVert& v2 = flip ? b : c;
	if (Length(Cross(v1.p - a.p, v2.p - a.p)) < 1e-6) return;

	Triangle t(a.p, v1.p, v2.p, mtl_id);
	t.uv[0] = a.uv;
	t.uv[1] = v1.uv;
	t.uv[2] = v2.uv;
	t.n[0] = Vec3d(a.n);
	t.n[1] = Vec3d(v1.n);
	t.n[2] = Vec3d(v2.n);
	t.has_normals = true;
	out.push_back(t);
}

// Exact Sutherland-Hodgman clip against sea_y(z) so zero underwater triangles exist and shorelines curve cleanly.
void EmitClippedAboveSea(std::vector<Triangle>& out, const ClipVert& a, const ClipVert& b, const ClipVert& c, int32_t mtl_id) {
	const ClipVert src[3] = { a, b, c };
	int above_cnt = 0;
	for (int i = 0; i < 3; ++i) {
		if (src[i].h_above_sea >= 0.0f) ++above_cnt;
	}
	if (above_cnt == 0) return;
	if (above_cnt == 3) {
		EmitTerrainTri(out, a, b, c, mtl_id);
		return;
	}

	ClipVert poly[4];
	int pn = 0;
	for (int i = 0; i < 3; ++i) {
		const ClipVert& cur = src[i];
		const ClipVert& nxt = src[(i + 1) % 3];
		const bool cur_in = cur.h_above_sea >= 0.0f;
		const bool nxt_in = nxt.h_above_sea >= 0.0f;
		if (cur_in) poly[pn++] = cur;
		if (cur_in != nxt_in) {
			const float denom = cur.h_above_sea - nxt.h_above_sea;
			const float t = (std::abs(denom) > 1e-6f) ? Saturate(cur.h_above_sea / denom) : 0.5f;
			poly[pn++] = LerpVert(cur, nxt, t);
		}
	}
	if (pn >= 3) EmitTerrainTri(out, poly[0], poly[1], poly[2], mtl_id);
	if (pn == 4) EmitTerrainTri(out, poly[0], poly[2], poly[3], mtl_id);
}

} // namespace

void FarLandscapeMesh::Init(RenderScene& scene, float surface_y, float slab_back_z, float ground_far_z,
	uint64_t terrain_seed, const Vec3i& soil_tex) {
	surface_y_ = surface_y;
	slab_back_z_ = slab_back_z;
	ground_far_z_ = ground_far_z;
	terrain_seed_ = terrain_seed;
	frame_counter_ = 1;
	chunk_to_slot_.clear();

	// 1. Pre-register 18 fixed-size procedural texture & material slots (reused in-place by LRU cache).
	const std::vector<Vec4f> init_px(
		static_cast<size_t>(kChunkTexW) * static_cast<size_t>(kChunkTexH),
		Vec4f(0.24f, 0.40f, 0.14f, 1.0f));
	slots_.clear();
	slots_.resize(kMaxChunkSlots);
	for (size_t i = 0; i < kMaxChunkSlots; ++i) {
		char tex_buf[32];
		char mtl_buf[32];
		std::snprintf(tex_buf, sizeof(tex_buf), "far_landscape_tex_%02zu", i);
		std::snprintf(mtl_buf, sizeof(mtl_buf), "far_landscape_slot_%02zu", i);
		slots_[i].tex_name = tex_buf;
		const Vec3i tex_info = scene.RegisterProceduralTexture(slots_[i].tex_name, kChunkTexW, kChunkTexH, init_px);

		Material terrain_mtl;
		terrain_mtl.diffuse = Vec3f(1.0f);
		terrain_mtl.ambient = Vec3f(0.5f);
		terrain_mtl.specular = Vec3f(0.04f);
		terrain_mtl.specular_exp = 8.0f;
		terrain_mtl.diffuse_texture = tex_info;
		terrain_mtl.alpha = 1.0f;
		terrain_mtl.bilinear_filter = true;
		slots_[i].material_id = scene.RegisterMaterial(mtl_buf, terrain_mtl);
		slots_[i].occupied = false;
		slots_[i].last_used_frame = 0;
		slots_[i].tris.clear();
	}

	// 2. Bake 150x150 darkened 3x3 tiled Soil.png texture for the underground cave back wall.
	constexpr int kWallTexRes = 150;
	std::vector<Vec4f> wall_px(static_cast<size_t>(kWallTexRes) * static_cast<size_t>(kWallTexRes));
	const auto& atlas = scene.TexturePixels();
	const bool has_soil = (soil_tex.z >= 0 && soil_tex.x > 0 && soil_tex.y > 0);
	for (int iy = 0; iy < kWallTexRes; ++iy) {
		for (int ix = 0; ix < kWallTexRes; ++ix) {
			Vec3f c(0.36f, 0.24f, 0.14f);
			if (has_soil) {
				const int sx = ix % soil_tex.x;
				const int sy = iy % soil_tex.y;
				const size_t idx = static_cast<size_t>(soil_tex.z) +
					static_cast<size_t>(sy) * static_cast<size_t>(soil_tex.x) + static_cast<size_t>(sx);
				if (idx < atlas.size()) c = Vec3f(atlas[idx].x, atlas[idx].y, atlas[idx].z);
			}
			c *= 0.52f;
			wall_px[static_cast<size_t>(iy) * static_cast<size_t>(kWallTexRes) + static_cast<size_t>(ix)] =
				Vec4f(c.x, c.y, c.z, 1.0f);
		}
	}
	const Vec3i wall_tex = scene.RegisterProceduralTexture("soil_back_wall_tile", kWallTexRes, kWallTexRes, wall_px);
	Material wall_mtl;
	wall_mtl.diffuse = Vec3f(1.0f);
	wall_mtl.ambient = Vec3f(0.5f);
	wall_mtl.specular = Vec3f(0.02f);
	wall_mtl.specular_exp = 6.0f;
	wall_mtl.diffuse_texture = wall_tex;
	wall_mtl.alpha = 1.0f;
	soil_wall_mtl_id_ = scene.RegisterMaterial("soil_back_wall", wall_mtl);

	initialized_ = true;

	// 3. Pre-warm the initial 10 chunks spanning [-1150, +1150] around spawn in parallel
	//    so Frame 1 bakes zero chunks.
#ifndef __wasm__
	const auto t0 = std::chrono::steady_clock::now();
#endif
	std::vector<int64_t> warm_chunks;
	warm_chunks.reserve(10);
	for (int64_t ix = -5; ix <= 4; ++ix) warm_chunks.push_back(ix);
	EnsureChunksBatch(scene, warm_chunks);
#ifndef __wasm__
	const double init_ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
	DG4_LOG_INFO("WORLD", "FarLandscapeMesh initialized (", chunk_to_slot_.size(), " chunks, ",
		TotalTerrainTriangleCount(), " tris) in ", init_ms, " ms");
#endif
}

void FarLandscapeMesh::SetSeed(uint64_t terrain_seed) {
	if (terrain_seed_ == terrain_seed && !chunk_to_slot_.empty()) return;
	terrain_seed_ = terrain_seed;
	chunk_to_slot_.clear();
	for (ChunkSlot& slot : slots_) {
		slot.occupied = false;
		slot.last_used_frame = 0;
		slot.tris.clear();
	}
}

void FarLandscapeMesh::BakeChunkData(int64_t chunk_ix, int32_t material_id,
	std::vector<Vec4f>& out_px, std::vector<Triangle>& out_tris) const {
	out_px.resize(static_cast<size_t>(kChunkTexW) * static_cast<size_t>(kChunkTexH));
	out_tris.clear();

	SkyState ts;
	ts.enabled = true;
	ts.surface_y = surface_y_;
	ts.slab_back_z = slab_back_z_;
	ts.ground_far_z = ground_far_z_;
	ts.terrain_seed = terrain_seed_;

	const uint32_t s_lo = static_cast<uint32_t>(terrain_seed_);
	const uint32_t s_hi = static_cast<uint32_t>(terrain_seed_ >> 32);
	const double x0 = static_cast<double>(chunk_ix) * kChunkWidth;
	const double x1 = static_cast<double>(chunk_ix + 1) * kChunkWidth;
	const float sea_y0 = surface_y_ + sky::kSeaLevelOffset;
	const float z_near = slab_back_z_;
	const float z_far = sky::kTerrainFarZ;

	// 1a. Sample TerrainHeight once on a padded 35x67 grid (exact power-of-2 steps for bit-identical edge normals).
	const double hx_step = kChunkWidth / static_cast<double>(kHGridW - 1);
	const double hz_step = static_cast<double>(z_far - z_near) / static_cast<double>(kHGridH - 1);
	const float inv_2dx = static_cast<float>(1.0 / (2.0 * hx_step));
	const float inv_2dz = static_cast<float>(1.0 / (2.0 * std::abs(hz_step)));
	std::vector<float> hpad(static_cast<size_t>(kHPadW) * static_cast<size_t>(kHPadH));
	for (int gy = 0; gy < kHPadH; ++gy) {
		const double pz = static_cast<double>(z_near) + static_cast<double>(gy - 1) * hz_step;
		const size_t row_off = static_cast<size_t>(gy) * static_cast<size_t>(kHPadW);
		if (pz >= static_cast<double>(ground_far_z_)) {
			for (int gx = 0; gx < kHPadW; ++gx) hpad[row_off + static_cast<size_t>(gx)] = surface_y_;
		} else {
			for (int gx = 0; gx < kHPadW; ++gx) {
				const double px = x0 + static_cast<double>(gx - 1) * hx_step;
				hpad[row_off + static_cast<size_t>(gx)] = sky::TerrainHeight(ts, px, pz);
			}
		}
	}

	std::vector<Vec3f> hnorm(static_cast<size_t>(kHGridW) * static_cast<size_t>(kHGridH));
	for (int j = 0; j < kHGridH; ++j) {
		const int gy = j + 1;
		for (int i = 0; i < kHGridW; ++i) {
			const int gx = i + 1;
			const float hl = hpad[static_cast<size_t>(gy) * static_cast<size_t>(kHPadW) + static_cast<size_t>(gx - 1)];
			const float hr = hpad[static_cast<size_t>(gy) * static_cast<size_t>(kHPadW) + static_cast<size_t>(gx + 1)];
			// hz_step < 0 (z moves toward -inf as gy increases): hd is -Z (gy+1), hu is +Z (gy-1).
			const float hd = hpad[static_cast<size_t>(gy + 1) * static_cast<size_t>(kHPadW) + static_cast<size_t>(gx)];
			const float hu = hpad[static_cast<size_t>(gy - 1) * static_cast<size_t>(kHPadW) + static_cast<size_t>(gx)];
			hnorm[static_cast<size_t>(j) * static_cast<size_t>(kHGridW) + static_cast<size_t>(i)] =
				SafeNormalize(Vec3f((hl - hr) * inv_2dx, 1.0f, (hd - hu) * inv_2dz), Vec3f(0.0f, 1.0f, 0.0f));
		}
	}

	// 1b. Bake 64x256 biome + meadow shelf + shoreline foam albedo texture via bilinear height/normal interp.
	for (int iy = 0; iy < kChunkTexH; ++iy) {
		const float v = static_cast<float>(iy) / static_cast<float>(kChunkTexH - 1);
		const float z = Mix(z_near, z_far, v);
		const float sea_y = CurvedSeaY(sea_y0, z);
		const double fy = static_cast<double>(v) * static_cast<double>(kHGridH - 1);
		const int j0 = std::min(static_cast<int>(fy), kHGridH - 2);
		const float ty = static_cast<float>(fy - static_cast<double>(j0));
		for (int ix = 0; ix < kChunkTexW; ++ix) {
			const double u = static_cast<double>(ix) / static_cast<double>(kChunkTexW - 1);
			const double x = x0 + (x1 - x0) * u;

			Vec3f albedo;
			if (z > ground_far_z_) {
				const float n1 = Fbm2D(x * 0.055, static_cast<double>(z) * 0.055, s_lo, s_hi, 0x301u, 3);
				const float n2 = Noise2D(x * 0.45, static_cast<double>(z) * 0.45, s_lo, s_hi, 0x317u);
				Vec3f g = Mix(Vec3f(0.22f, 0.38f, 0.13f), Vec3f(0.36f, 0.46f, 0.17f), n1);
				g = Mix(g, Vec3f(0.43f, 0.35f, 0.22f),
					SmoothStep(0.64f, 0.78f, Fbm2D(x * 0.022 + 5.0, static_cast<double>(z) * 0.022, s_lo, s_hi, 0x331u, 3)));
				g *= 0.88f + 0.24f * n2;
				g = Mix(g, Vec3f(0.40f, 0.28f, 0.17f) * (0.9f + 0.2f * n2),
					SmoothStep(slab_back_z_ - 1.8f, slab_back_z_ - 0.2f, z));
				const float far_blend = SmoothStep(ground_far_z_ + 12.0f, ground_far_z_, z);
				albedo = Mix(g, Vec3f(0.22f, 0.39f, 0.13f), far_blend * 0.65f);
			} else {
				const double fx = u * static_cast<double>(kHGridW - 1);
				const int i0 = std::min(static_cast<int>(fx), kHGridW - 2);
				const float tx = static_cast<float>(fx - static_cast<double>(i0));

				const float h00 = hpad[static_cast<size_t>(j0 + 1) * static_cast<size_t>(kHPadW) + static_cast<size_t>(i0 + 1)];
				const float h10 = hpad[static_cast<size_t>(j0 + 1) * static_cast<size_t>(kHPadW) + static_cast<size_t>(i0 + 2)];
				const float h01 = hpad[static_cast<size_t>(j0 + 2) * static_cast<size_t>(kHPadW) + static_cast<size_t>(i0 + 1)];
				const float h11 = hpad[static_cast<size_t>(j0 + 2) * static_cast<size_t>(kHPadW) + static_cast<size_t>(i0 + 2)];
				const float hc = Mix(Mix(h00, h10, tx), Mix(h01, h11, tx), ty);

				const Vec3f& n00 = hnorm[static_cast<size_t>(j0) * static_cast<size_t>(kHGridW) + static_cast<size_t>(i0)];
				const Vec3f& n10 = hnorm[static_cast<size_t>(j0) * static_cast<size_t>(kHGridW) + static_cast<size_t>(i0 + 1)];
				const Vec3f& n01 = hnorm[static_cast<size_t>(j0 + 1) * static_cast<size_t>(kHGridW) + static_cast<size_t>(i0)];
				const Vec3f& n11 = hnorm[static_cast<size_t>(j0 + 1) * static_cast<size_t>(kHGridW) + static_cast<size_t>(i0 + 1)];
				const Vec3f n = SafeNormalize(Mix(Mix(n00, n10, tx), Mix(n01, n11, tx), ty), Vec3f(0.0f, 1.0f, 0.0f));

				const float rel = hc - surface_y_;
				const float alt_sea = hc - sea_y;
				const float slope = 1.0f - std::clamp(n.y, 0.0f, 1.0f);
				const float tex_n = Fbm2D(x * 0.045, static_cast<double>(z) * 0.045 + 3.0, s_lo, s_hi, 0x401u, 3);
				const float fine_n = Noise2D(x * 0.22, static_cast<double>(z) * 0.22, s_lo, s_hi, 0x419u);

				const Vec3f beach = Vec3f(0.74f, 0.66f, 0.48f);
				const Vec3f coast_rock = Vec3f(0.30f, 0.29f, 0.31f);
				const Vec3f shore = Mix(beach, coast_rock, SmoothStep(0.22f, 0.36f, slope));
				const Vec3f meadow = Mix(Vec3f(0.22f, 0.40f, 0.13f), Vec3f(0.38f, 0.47f, 0.18f), tex_n);
				const Vec3f dry_grass = Vec3f(0.46f, 0.41f, 0.24f);
				const Vec3f plain = Mix(meadow, dry_grass, SmoothStep(0.62f, 0.80f, tex_n) * (1.0f - SmoothStep(4.0f, 20.0f, rel)));
				const Vec3f steppe = Vec3f(0.30f, 0.42f, 0.18f);
				const float strata = 0.5f + 0.5f * std::sin(rel * 0.65f + tex_n * 2.5f);
				const Vec3f sandstone = Mix(Vec3f(0.42f, 0.35f, 0.28f), Vec3f(0.55f, 0.45f, 0.34f), strata);
				const Vec3f forest = Mix(Vec3f(0.11f, 0.25f, 0.14f), Vec3f(0.21f, 0.36f, 0.17f), tex_n);
				const Vec3f granite = Mix(Vec3f(0.32f, 0.33f, 0.39f), Vec3f(0.52f, 0.49f, 0.48f), tex_n);
				const Vec3f snow = Vec3f(0.95f, 0.97f, 1.0f);

				albedo = Mix(shore, plain, SmoothStep(2.2f, 8.5f, alt_sea));
				const float shelf_blend = 1.0f - SmoothStep(0.0f, 24.0f, ground_far_z_ - z);
				albedo = Mix(albedo, meadow, shelf_blend * 0.85f);
				albedo = Mix(albedo, forest, SmoothStep(5.0f, 19.0f, rel) * (1.0f - SmoothStep(0.38f, 0.60f, slope)));
				// Elevated plateau / mesa flat steppe tops + stratified sandstone escarpment walls.
				const float plateau_top = SmoothStep(18.0f, 26.0f, rel) * (1.0f - SmoothStep(56.0f, 68.0f, rel)) *
					(1.0f - SmoothStep(0.12f, 0.20f, slope));
				const float escarpment = SmoothStep(10.0f, 20.0f, rel) * (1.0f - SmoothStep(52.0f, 66.0f, rel)) *
					SmoothStep(0.30f, 0.44f, slope);
				albedo = Mix(albedo, steppe, plateau_top * 0.78f);
				albedo = Mix(albedo, sandstone, escarpment * 0.82f);
				// Alpine granite crags & slope-masked glacier snowcaps.
				const float rock_mask = std::max(SmoothStep(40.0f, 58.0f, rel + (tex_n - 0.5f) * 16.0f), SmoothStep(0.42f, 0.60f, slope));
				albedo = Mix(albedo, granite, rock_mask);
				const float snow_elev = rel + (tex_n - 0.5f) * 18.0f + n.y * 16.0f - slope * 38.0f;
				albedo = Mix(albedo, snow, SmoothStep(60.0f, 78.0f, snow_elev) * SmoothStep(44.0f, 62.0f, rel) * (1.0f - SmoothStep(0.48f, 0.66f, slope)));
				albedo *= (0.90f + 0.18f * fine_n);

				const float foam = (1.0f - SmoothStep(0.0f, 1.65f, std::max(alt_sea, 0.0f))) *
					(0.65f + 0.35f * Noise2D(x * 0.25, static_cast<double>(z) * 0.25, s_lo, s_hi, 0x433u));
				if (alt_sea < 2.4f) {
					albedo = Mix(albedo, Vec3f(0.90f, 0.95f, 0.99f), Saturate(foam * 0.85f));
				}
			}
			out_px[static_cast<size_t>(iy) * static_cast<size_t>(kChunkTexW) + static_cast<size_t>(ix)] =
				Vec4f(albedo.x, albedo.y, albedo.z, 1.0f);
		}
	}

	// 2. Build Z row table & vertex grid (shared exact edge coordinates across adjacent chunks).
	std::vector<float> zs;
	zs.reserve(kTotalRowsZ + 1);
	zs.push_back(slab_back_z_);
	zs.push_back(slab_back_z_ - 2.0f);
	zs.push_back(Mix(slab_back_z_ - 2.0f, ground_far_z_, 0.36f));
	zs.push_back(ground_far_z_);
	for (int r = 1; r <= kTerrainRows; ++r) {
		const float tv = static_cast<float>(r) / static_cast<float>(kTerrainRows);
		const float zv = ground_far_z_ + (z_far - ground_far_z_) * (0.35f * tv + 0.65f * tv * tv);
		zs.push_back(zv);
	}

	const int cols = kColsPerChunk + 1;
	const int rows = static_cast<int>(zs.size());
	std::vector<ClipVert> grid(static_cast<size_t>(cols) * static_cast<size_t>(rows));
	for (int rz = 0; rz < rows; ++rz) {
		const float z = zs[static_cast<size_t>(rz)];
		const float uv_v = Saturate((z - z_near) / (z_far - z_near));
		const float sea_y = CurvedSeaY(sea_y0, z);
		const bool is_shelf = (rz <= kShelfRows);
		for (int cx = 0; cx < cols; ++cx) {
			const double uv_u = static_cast<double>(cx) / static_cast<double>(kColsPerChunk);
			const double x = (cx == kColsPerChunk) ? x1 : (x0 + (x1 - x0) * uv_u);
			ClipVert cv;
			if (is_shelf) {
				cv.p = Vec3d(x, surface_y_, z);
				cv.n = Vec3f(0.0f, 1.0f, 0.0f);
				cv.h_above_sea = surface_y_ - sea_y;
			} else {
				const double eps_x = 0.5 * (kChunkWidth / static_cast<double>(kColsPerChunk));
				const float z_prev = zs[static_cast<size_t>(rz - 1)];
				const float z_next = (rz + 1 < rows) ? zs[static_cast<size_t>(rz + 1)] : (z + (z - z_prev));
				const double eps_z = std::max(3.0, 0.25 * static_cast<double>(std::abs(z_prev - z_next)));
				const float h  = sky::TerrainHeight(ts, x, static_cast<double>(z));
				const float hl = sky::TerrainHeight(ts, x - eps_x, static_cast<double>(z));
				const float hr = sky::TerrainHeight(ts, x + eps_x, static_cast<double>(z));
				const float hd = sky::TerrainHeight(ts, x, static_cast<double>(z) - eps_z);
				const float hu = sky::TerrainHeight(ts, x, static_cast<double>(z) + eps_z);
				cv.p = Vec3d(x, h, z);
				cv.n = SafeNormalize(Vec3f(
					(hl - hr) / static_cast<float>(2.0 * eps_x),
					1.0f,
					(hd - hu) / static_cast<float>(2.0 * eps_z)), Vec3f(0.0f, 1.0f, 0.0f));
				cv.h_above_sea = h - sea_y;
			}
			cv.uv = Vec2f(static_cast<float>(uv_u), uv_v);
			grid[static_cast<size_t>(rz) * static_cast<size_t>(cols) + static_cast<size_t>(cx)] = cv;
		}
	}

	// 3. Emit shoreline-clipped triangles against curved ocean sea_y(z).
	for (int rz = 0; rz < rows - 1; ++rz) {
		for (int cx = 0; cx < kColsPerChunk; ++cx) {
			const ClipVert& v00 = grid[static_cast<size_t>(rz) * static_cast<size_t>(cols) + static_cast<size_t>(cx)];
			const ClipVert& v10 = grid[static_cast<size_t>(rz) * static_cast<size_t>(cols) + static_cast<size_t>(cx + 1)];
			const ClipVert& v01 = grid[static_cast<size_t>(rz + 1) * static_cast<size_t>(cols) + static_cast<size_t>(cx)];
			const ClipVert& v11 = grid[static_cast<size_t>(rz + 1) * static_cast<size_t>(cols) + static_cast<size_t>(cx + 1)];
			EmitClippedAboveSea(out_tris, v00, v01, v11, material_id);
			EmitClippedAboveSea(out_tris, v00, v11, v10, material_id);
		}
	}
}

std::vector<size_t> FarLandscapeMesh::EnsureChunksBatch(RenderScene& scene, const std::vector<int64_t>& chunk_indices) {
	std::vector<size_t> result(chunk_indices.size(), 0);
	std::vector<bool> need_assign(chunk_indices.size(), false);

	// 1. Touch all already-cached chunks first so this frame never evicts a needed slot.
	for (size_t i = 0; i < chunk_indices.size(); ++i) {
		auto it = chunk_to_slot_.find(chunk_indices[i]);
		if (it != chunk_to_slot_.end()) {
			slots_[it->second].last_used_frame = frame_counter_;
			result[i] = it->second;
		} else {
			need_assign[i] = true;
		}
	}

	// 2. Reserve LRU slots for missing chunks (deduplicating any repeated chunk indices).
	struct BakeJob {
		size_t slot_idx = 0;
		int64_t chunk_ix = 0;
		int32_t material_id = 0;
		std::vector<Vec4f> out_px;
		std::vector<Triangle> out_tris;
	};
	std::vector<BakeJob> jobs;
	for (size_t i = 0; i < chunk_indices.size(); ++i) {
		if (!need_assign[i]) continue;
		const int64_t chunk_ix = chunk_indices[i];
		auto dup = chunk_to_slot_.find(chunk_ix);
		if (dup != chunk_to_slot_.end()) {
			slots_[dup->second].last_used_frame = frame_counter_;
			result[i] = dup->second;
			continue;
		}

		size_t target = 0;
		bool found_free = false;
		for (size_t s = 0; s < slots_.size(); ++s) {
			if (!slots_[s].occupied) {
				target = s;
				found_free = true;
				break;
			}
		}
		if (!found_free) {
			uint64_t oldest = slots_[0].last_used_frame;
			for (size_t s = 1; s < slots_.size(); ++s) {
				if (slots_[s].last_used_frame < oldest) {
					oldest = slots_[s].last_used_frame;
					target = s;
				}
			}
			chunk_to_slot_.erase(slots_[target].chunk_ix);
		}

		ChunkSlot& slot = slots_[target];
		slot.occupied = true;
		slot.chunk_ix = chunk_ix;
		slot.last_used_frame = frame_counter_;
		slot.tris.clear();
		chunk_to_slot_[chunk_ix] = target;
		result[i] = target;

		BakeJob job;
		job.slot_idx = target;
		job.chunk_ix = chunk_ix;
		job.material_id = slot.material_id;
		jobs.push_back(std::move(job));
	}

	if (jobs.empty()) return result;

	// 3. Bake missing chunks (parallelized when >= 2 chunks are missing; zero shared mutable state).
	if (jobs.size() == 1) {
		BakeChunkData(jobs[0].chunk_ix, jobs[0].material_id, jobs[0].out_px, jobs[0].out_tris);
	} else {
#ifdef __wasm__
		for (BakeJob& job : jobs) {
			BakeChunkData(job.chunk_ix, job.material_id, job.out_px, job.out_tris);
		}
#else
		const unsigned hw = std::thread::hardware_concurrency();
		const size_t n_threads = std::min(jobs.size(), static_cast<size_t>(std::max(1u, hw)));
		if (n_threads <= 1) {
			for (BakeJob& job : jobs) {
				BakeChunkData(job.chunk_ix, job.material_id, job.out_px, job.out_tris);
			}
		} else {
			std::atomic<size_t> next_job{ 0 };
			std::vector<std::thread> workers;
			workers.reserve(n_threads);
			for (size_t t = 0; t < n_threads; ++t) {
				workers.emplace_back([&]() {
					for (;;) {
						const size_t idx = next_job.fetch_add(1, std::memory_order_relaxed);
						if (idx >= jobs.size()) break;
						BakeJob& job = jobs[idx];
						BakeChunkData(job.chunk_ix, job.material_id, job.out_px, job.out_tris);
					}
				});
			}
			for (std::thread& w : workers) w.join();
		}
#endif
	}

	// 4. Upload textures in-place and commit triangles on the main thread.
	for (BakeJob& job : jobs) {
		ChunkSlot& slot = slots_[job.slot_idx];
		scene.RegisterProceduralTexture(slot.tex_name, kChunkTexW, kChunkTexH, job.out_px);
		slot.tris = std::move(job.out_tris);
	}

	return result;
}

size_t FarLandscapeMesh::TotalTerrainTriangleCount() const {
	size_t n = 0;
	for (const ChunkSlot& s : slots_) {
		if (s.occupied) n += s.tris.size();
	}
	return n;
}

void FarLandscapeMesh::EmitVisible(RenderScene& scene, std::vector<Triangle>& out, const XYBounds& visible, const CameraState& cam) {
	if (!initialized_) return;
	++frame_counter_;

	// 1. Stream visible 230 m chunks on demand around arbitrary camera X (capped so a frame never evicts itself).
	const double dist_far = std::max(120.0, cam.position.z - static_cast<double>(sky::kTerrainFarZ));
	const double half_x = std::min(kMaxViewHalfX, std::tan(cam.fov * 0.5) * dist_far + 180.0);
	const int64_t ix0 = static_cast<int64_t>(std::floor((cam.position.x - half_x) / kChunkWidth));
	const int64_t ix1 = static_cast<int64_t>(std::floor((cam.position.x + half_x) / kChunkWidth));

	std::vector<int64_t> needed;
	needed.reserve(static_cast<size_t>(std::max<int64_t>(0, ix1 - ix0 + 1)));
	for (int64_t ix = ix0; ix <= ix1; ++ix) needed.push_back(ix);
	const std::vector<size_t> slot_indices = EnsureChunksBatch(scene, needed);
	for (size_t slot_idx : slot_indices) {
		const auto& ts = slots_[slot_idx].tris;
		out.insert(out.end(), ts.begin(), ts.end());
	}

	// 2. Emit recessed 18x18 m tiled soil back-wall quads strictly below y = surface_y.
	if (visible.y_min < static_cast<double>(surface_y_)) {
		const double wall_z = static_cast<double>(slab_back_z_) - 0.02;
		const double tile = static_cast<double>(kWallTileSize);
		const double x_start = std::floor((visible.x_min - tile) / tile) * tile;
		const double x_end   = std::ceil((visible.x_max + tile) / tile) * tile;
		const double y_start = std::floor((visible.y_min - tile) / tile) * tile;
		const double y_top   = static_cast<double>(surface_y_);

		for (double y0 = y_start; y0 < y_top - 1e-4; y0 += tile) {
			const double y1 = std::min(y0 + tile, y_top);
			const float v0 = static_cast<float>(Fract(static_cast<float>(y0 / tile)));
			const float v_span = static_cast<float>((y1 - y0) / tile);
			const float v_bot = 1.0f - v0;
			const float v_top = 1.0f - (v0 + v_span);
			for (double x0 = x_start; x0 < x_end - 1e-4; x0 += tile) {
				const double x1 = x0 + tile;
				Triangle t0(Vec3d(x0, y0, wall_z), Vec3d(x1, y0, wall_z), Vec3d(x1, y1, wall_z), soil_wall_mtl_id_);
				t0.uv[0] = Vec2f(0.0f, v_bot);
				t0.uv[1] = Vec2f(1.0f, v_bot);
				t0.uv[2] = Vec2f(1.0f, v_top);
				t0.n[0] = t0.n[1] = t0.n[2] = Vec3d(0.0, 0.0, 1.0);
				t0.has_normals = true;
				out.push_back(t0);

				Triangle t1(Vec3d(x0, y0, wall_z), Vec3d(x1, y1, wall_z), Vec3d(x0, y1, wall_z), soil_wall_mtl_id_);
				t1.uv[0] = Vec2f(0.0f, v_bot);
				t1.uv[1] = Vec2f(1.0f, v_top);
				t1.uv[2] = Vec2f(0.0f, v_top);
				t1.n[0] = t1.n[1] = t1.n[2] = Vec3d(0.0, 0.0, 1.0);
				t1.has_normals = true;
				out.push_back(t1);
			}
		}
	}
}

} // namespace dg4
