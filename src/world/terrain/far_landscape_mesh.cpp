#include "world/terrain/far_landscape_mesh.hpp"

#include "render/sky_model.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace dg4 {
namespace {

constexpr float kMeshHalfX   = 920.0f;
constexpr int   kChunksX     = 8;
constexpr int   kColsPerChunk = 13;
constexpr int   kTotalColsX  = kChunksX * kColsPerChunk; // 104 columns (~17.7 m spacing)
constexpr int   kShelfRows   = 3;                        // [-2.5..-4.5, -4.5..-16, -16..-36]
constexpr int   kTerrainRows = 40;                       // [-36..-1050] non-uniform density
constexpr int   kTotalRowsZ  = kShelfRows + kTerrainRows;

constexpr int kBiomeTexW = 512;
constexpr int kBiomeTexH = 256;

constexpr float kWallTileSize = 18.0f; // 3x3 grid of 6m blocks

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
inline float Hash2(int32_t x, int32_t y) {
	return static_cast<float>(Pcg(static_cast<uint32_t>(x) ^ Pcg(static_cast<uint32_t>(y) + 0x9E3779B9u))) *
		(1.0f / 4294967296.0f);
}
float Noise2(float x, float y) {
	const float ix = std::floor(x), iy = std::floor(y);
	const float fx = x - ix, fy = y - iy;
	const float ux = fx * fx * (3.0f - 2.0f * fx);
	const float uy = fy * fy * (3.0f - 2.0f * fy);
	const int32_t xi = static_cast<int32_t>(ix), yi = static_cast<int32_t>(iy);
	return Mix(Mix(Hash2(xi, yi), Hash2(xi + 1, yi), ux),
	           Mix(Hash2(xi, yi + 1), Hash2(xi + 1, yi + 1), ux), uy);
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
	float seed, const Vec3i& soil_tex) {
	surface_y_ = surface_y;
	slab_back_z_ = slab_back_z;
	ground_far_z_ = ground_far_z;

	SkyState ts;
	ts.enabled = true;
	ts.surface_y = surface_y;
	ts.slab_back_z = slab_back_z;
	ts.ground_far_z = ground_far_z;
	ts.seed = seed;

	const float sea_y0 = surface_y + sky::kSeaLevelOffset;
	const float z_near = slab_back_z;
	const float z_far = sky::kTerrainFarZ;

	// 1. Bake 512x256 biome + meadow shelf + shoreline foam albedo texture.
	std::vector<Vec4f> biome_px(static_cast<size_t>(kBiomeTexW) * static_cast<size_t>(kBiomeTexH));
	for (int iy = 0; iy < kBiomeTexH; ++iy) {
		const float v = static_cast<float>(iy) / static_cast<float>(kBiomeTexH - 1);
		const float z = Mix(z_near, z_far, v);
		const float sea_y = CurvedSeaY(sea_y0, z);
		for (int ix = 0; ix < kBiomeTexW; ++ix) {
			const float u = static_cast<float>(ix) / static_cast<float>(kBiomeTexW - 1);
			const float x = Mix(-kMeshHalfX, kMeshHalfX, u);

			Vec3f albedo;
			if (z > ground_far_z) {
				// Flat rear station meadow shelf matching legacy AnalyticAlbedo look.
				const float n1 = Fbm2(x * 0.055f, z * 0.055f, 3);
				const float n2 = Noise2(x * 0.45f, z * 0.45f);
				Vec3f g = Mix(Vec3f(0.22f, 0.38f, 0.13f), Vec3f(0.36f, 0.46f, 0.17f), n1);
				g = Mix(g, Vec3f(0.43f, 0.35f, 0.22f), SmoothStep(0.64f, 0.78f, Fbm2(x * 0.022f + 5.0f, z * 0.022f, 3)));
				g *= 0.88f + 0.24f * n2;
				g = Mix(g, Vec3f(0.40f, 0.28f, 0.17f) * (0.9f + 0.2f * n2), SmoothStep(slab_back_z - 1.8f, slab_back_z - 0.2f, z));
				const float far_blend = SmoothStep(ground_far_z + 12.0f, ground_far_z, z);
				albedo = Mix(g, Vec3f(0.22f, 0.39f, 0.13f), far_blend * 0.65f);
			} else {
				const float eps = 3.5f;
				const float hc = sky::TerrainHeight(ts, x, z);
				const float hl = sky::TerrainHeight(ts, x - eps, z);
				const float hr = sky::TerrainHeight(ts, x + eps, z);
				const float hd = sky::TerrainHeight(ts, x, z - eps);
				const float hu = sky::TerrainHeight(ts, x, z + eps);
				const Vec3f n = SafeNormalize(Vec3f(hl - hr, 2.0f * eps, hd - hu), Vec3f(0.0f, 1.0f, 0.0f));

				const float rel = hc - surface_y;
				const float alt_sea = hc - sea_y;
				const float slope = 1.0f - std::clamp(n.y, 0.0f, 1.0f);
				const float tex_n = Fbm2(x * 0.045f + seed, z * 0.045f + 3.0f, 3);
				const float fine_n = Noise2(x * 0.22f, z * 0.22f);

				const Vec3f shore = Mix(Vec3f(0.46f, 0.40f, 0.28f), Vec3f(0.32f, 0.30f, 0.28f), SmoothStep(0.28f, 0.60f, slope));
				const Vec3f meadow = Mix(Vec3f(0.22f, 0.39f, 0.13f), Vec3f(0.34f, 0.46f, 0.17f), tex_n);
				const Vec3f forest = Mix(Vec3f(0.12f, 0.25f, 0.14f), Vec3f(0.21f, 0.35f, 0.17f), tex_n);
				const Vec3f granite = Mix(Vec3f(0.33f, 0.33f, 0.38f), Vec3f(0.51f, 0.47f, 0.45f), tex_n);
				const Vec3f snow = Vec3f(0.94f, 0.96f, 1.0f);

				albedo = Mix(shore, meadow, SmoothStep(1.8f, 9.5f, alt_sea));
				const float shelf_blend = 1.0f - SmoothStep(0.0f, 22.0f, ground_far_z - z);
				albedo = Mix(albedo, meadow, shelf_blend * 0.85f);
				albedo = Mix(albedo, forest, SmoothStep(4.0f, 16.0f, rel) * (1.0f - SmoothStep(0.42f, 0.66f, slope)));
				const float rock_mask = std::max(SmoothStep(28.0f, 52.0f, rel + (tex_n - 0.5f) * 18.0f), SmoothStep(0.34f, 0.58f, slope));
				albedo = Mix(albedo, granite, rock_mask);
				const float snow_elev = rel + (tex_n - 0.5f) * 22.0f + n.y * 18.0f - slope * 32.0f;
				albedo = Mix(albedo, snow, SmoothStep(54.0f, 74.0f, snow_elev) * SmoothStep(34.0f, 52.0f, rel));
				albedo *= (0.90f + 0.18f * fine_n);

				// Crisp white surf foam ribbon along the exact waterline.
				const float foam = (1.0f - SmoothStep(0.0f, 1.55f, std::max(alt_sea, 0.0f))) *
					(0.65f + 0.35f * Noise2(x * 0.25f, z * 0.25f));
				if (alt_sea < 2.2f) {
					albedo = Mix(albedo, Vec3f(0.90f, 0.95f, 0.99f), Saturate(foam * 0.85f));
				}
			}
			biome_px[static_cast<size_t>(iy) * static_cast<size_t>(kBiomeTexW) + static_cast<size_t>(ix)] =
				Vec4f(albedo.x, albedo.y, albedo.z, 1.0f);
		}
	}

	const Vec3i biome_tex = scene.RegisterProceduralTexture("far_landscape_albedo", kBiomeTexW, kBiomeTexH, biome_px);
	Material terrain_mtl;
	terrain_mtl.diffuse = Vec3f(1.0f);
	terrain_mtl.ambient = Vec3f(0.5f);
	terrain_mtl.specular = Vec3f(0.04f);
	terrain_mtl.specular_exp = 8.0f;
	terrain_mtl.diffuse_texture = biome_tex;
	terrain_mtl.alpha = 1.0f;
	terrain_mtl_id_ = scene.RegisterMaterial("far_landscape_terrain", terrain_mtl);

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
				const size_t idx = static_cast<size_t>(soil_tex.z) + static_cast<size_t>(sy) * static_cast<size_t>(soil_tex.x) + static_cast<size_t>(sx);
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

	// 3. Build Z row table: flat shelf [-2.5, -4.5, -16, -36] + curved-density terrain rows [-36..-1050].
	std::vector<float> zs;
	zs.reserve(kTotalRowsZ + 1);
	zs.push_back(slab_back_z);
	zs.push_back(slab_back_z - 2.0f);
	zs.push_back(Mix(slab_back_z - 2.0f, ground_far_z, 0.36f));
	zs.push_back(ground_far_z);
	for (int r = 1; r <= kTerrainRows; ++r) {
		const float tv = static_cast<float>(r) / static_cast<float>(kTerrainRows);
		const float zv = ground_far_z + (z_far - ground_far_z) * (0.35f * tv + 0.65f * tv * tv);
		zs.push_back(zv);
	}

	// Precompute vertex grid (positions, smooth normals, UVs, height above sea).
	const int cols = kTotalColsX + 1;
	const int rows = static_cast<int>(zs.size());
	std::vector<ClipVert> grid(static_cast<size_t>(cols) * static_cast<size_t>(rows));
	for (int rz = 0; rz < rows; ++rz) {
		const float z = zs[static_cast<size_t>(rz)];
		const float uv_v = Saturate((z - z_near) / (z_far - z_near));
		const float sea_y = CurvedSeaY(sea_y0, z);
		const bool is_shelf = (rz <= kShelfRows);
		for (int cx = 0; cx < cols; ++cx) {
			const float uv_u = static_cast<float>(cx) / static_cast<float>(kTotalColsX);
			const float x = Mix(-kMeshHalfX, kMeshHalfX, uv_u);
			ClipVert cv;
			if (is_shelf) {
				cv.p = Vec3d(x, surface_y, z);
				cv.n = Vec3f(0.0f, 1.0f, 0.0f);
				cv.h_above_sea = surface_y - sea_y;
			} else {
				const float h = sky::TerrainHeight(ts, x, z);
				const float eps = 3.0f;
				const float hl = sky::TerrainHeight(ts, x - eps, z);
				const float hr = sky::TerrainHeight(ts, x + eps, z);
				const float hd = sky::TerrainHeight(ts, x, z - eps);
				const float hu = sky::TerrainHeight(ts, x, z + eps);
				cv.p = Vec3d(x, h, z);
				cv.n = SafeNormalize(Vec3f(hl - hr, 2.0f * eps, hd - hu), Vec3f(0.0f, 1.0f, 0.0f));
				cv.h_above_sea = h - sea_y;
			}
			cv.uv = Vec2f(uv_u, uv_v);
			grid[static_cast<size_t>(rz) * static_cast<size_t>(cols) + static_cast<size_t>(cx)] = cv;
		}
	}

	// 4. Split into 8 X-chunks and clip every triangle against sea_y(z).
	chunks_.clear();
	chunks_.resize(kChunksX);
	for (int ch = 0; ch < kChunksX; ++ch) {
		const int c0 = ch * kColsPerChunk;
		const int c1 = c0 + kColsPerChunk;
		TerrainChunk& tc = chunks_[static_cast<size_t>(ch)];
		tc.x_min = Mix(-kMeshHalfX, kMeshHalfX, static_cast<float>(c0) / static_cast<float>(kTotalColsX));
		tc.x_max = Mix(-kMeshHalfX, kMeshHalfX, static_cast<float>(c1) / static_cast<size_t>(kTotalColsX));

		for (int rz = 0; rz < rows - 1; ++rz) {
			for (int cx = c0; cx < c1; ++cx) {
				const ClipVert& v00 = grid[static_cast<size_t>(rz) * static_cast<size_t>(cols) + static_cast<size_t>(cx)];
				const ClipVert& v10 = grid[static_cast<size_t>(rz) * static_cast<size_t>(cols) + static_cast<size_t>(cx + 1)];
				const ClipVert& v01 = grid[static_cast<size_t>(rz + 1) * static_cast<size_t>(cols) + static_cast<size_t>(cx)];
				const ClipVert& v11 = grid[static_cast<size_t>(rz + 1) * static_cast<size_t>(cols) + static_cast<size_t>(cx + 1)];
				EmitClippedAboveSea(tc.tris, v00, v01, v11, terrain_mtl_id_);
				EmitClippedAboveSea(tc.tris, v00, v11, v10, terrain_mtl_id_);
			}
		}
	}

	initialized_ = true;
}

size_t FarLandscapeMesh::TotalTerrainTriangleCount() const {
	size_t n = 0;
	for (const auto& c : chunks_) n += c.tris.size();
	return n;
}

void FarLandscapeMesh::EmitVisible(std::vector<Triangle>& out, const XYBounds& visible, const CameraState& cam) const {
	if (!initialized_) return;

	// 1. Emit visible 3D terrain + meadow shelf chunks overlapping the far horizontal frustum.
	const double dist_far = std::max(120.0, cam.position.z - static_cast<double>(sky::kTerrainFarZ));
	const double half_x = std::tan(cam.fov * 0.5) * dist_far + 180.0;
	const float vx0 = static_cast<float>(cam.position.x - half_x);
	const float vx1 = static_cast<float>(cam.position.x + half_x);

	for (const TerrainChunk& tc : chunks_) {
		if (tc.x_max >= vx0 && tc.x_min <= vx1) {
			out.insert(out.end(), tc.tris.begin(), tc.tris.end());
		}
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
