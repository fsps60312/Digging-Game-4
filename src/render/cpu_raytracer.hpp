#pragma once

#include "render/bvh_builder.hpp"
#include "render/render_scene.hpp"

#include <cstdint>
#include <string>
#include <vector>

namespace dg4 {

struct CpuRenderOptions {
	int width = 800;
	int height = 500;
	bool enable_sbvh = true;
	bool ssaa_2x = false;              // 2x2 supersampling for crisp silhouettes
	bool sky_gradient = true;          // subtle slate sky gradient on misses (false = raw shader black)
	uint32_t frame_seed = 0;           // R2 temporal seed for sub-pixel jitter
	bool jitter_subpixel = true;       // IGN+R2 sub-pixel camera jitter (anti-Moire & anti-aliasing)
	Vec3f sky_top{ 0.14f, 0.21f, 0.31f };
	Vec3f sky_horizon{ 0.34f, 0.42f, 0.52f };
};

struct CpuTraceStats {
	uint64_t pixels = 0;
	uint64_t primary_rays = 0;
	uint64_t shadow_rays = 0;
	uint64_t bvh4_node_visits = 0;
	uint64_t tri_tests = 0;
	uint64_t backdrop_evals = 0;
	uint32_t max_bvh4_nodes_per_pixel = 0;
	uint32_t max_tri_tests_per_pixel = 0;
	uint32_t max_shadow_rays_per_pixel = 0;
	uint32_t max_layers_per_pixel = 0;

	double AvgBvh4NodesPerPixel() const {
		return pixels > 0 ? static_cast<double>(bvh4_node_visits) / static_cast<double>(pixels) : 0.0;
	}
	double AvgTriTestsPerPixel() const {
		return pixels > 0 ? static_cast<double>(tri_tests) / static_cast<double>(pixels) : 0.0;
	}
	double AvgShadowRaysPerPixel() const {
		return pixels > 0 ? static_cast<double>(shadow_rays) / static_cast<double>(pixels) : 0.0;
	}
	double AvgPrimaryRaysPerPixel() const {
		return pixels > 0 ? static_cast<double>(primary_rays) / static_cast<double>(pixels) : 0.0;
	}
};

// Zero-dependency headless CPU software ray tracer mirroring shaders/raytrace.comp
// (same BVH4 tree, smooth per-vertex normals, textures, Blinn-Phong shading, hard shadows,
// and 8-layer translucency + opaque fallback). Enables self-verification in WSL/CI without a GPU.
class CpuRaytracer {
public:
	// Renders `scene` into a tightly packed top-to-bottom RGBA8 pixel buffer (`out_rgba`).
	// Note: calls bvh.Build(scene.Triangles()), reordering scene.Triangles() into leaf order.
	// If `out_stats` is non-null, records exact deterministic traversal counters across all pixels.
	void Render(RenderScene& scene, const CpuRenderOptions& opts, std::vector<uint8_t>& out_rgba,
		CpuTraceStats* out_stats = nullptr);

	// Convenience helper: renders `scene` and writes directly to a lossless PNG file.
	bool RenderToPng(RenderScene& scene, const CpuRenderOptions& opts,
		const std::string& png_path, std::string* out_error = nullptr);

	const BVHBuilder& LastBvh() const { return bvh_; }

private:
	BVHBuilder bvh_;
};

} // namespace dg4
