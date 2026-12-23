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
	Vec3f sky_top{ 0.14f, 0.21f, 0.31f };
	Vec3f sky_horizon{ 0.34f, 0.42f, 0.52f };
};

// Zero-dependency headless CPU software ray tracer mirroring shaders/raytrace.comp
// (same BVH4 tree, smooth per-vertex normals, textures, Blinn-Phong shading, hard shadows,
// and 8-layer translucency + opaque fallback). Enables self-verification in WSL/CI without a GPU.
class CpuRaytracer {
public:
	// Renders `scene` into a tightly packed top-to-bottom RGBA8 pixel buffer (`out_rgba`).
	// Note: calls bvh.Build(scene.Triangles()), reordering scene.Triangles() into leaf order.
	void Render(RenderScene& scene, const CpuRenderOptions& opts, std::vector<uint8_t>& out_rgba);

	// Convenience helper: renders `scene` and writes directly to a lossless PNG file.
	bool RenderToPng(RenderScene& scene, const CpuRenderOptions& opts,
		const std::string& png_path, std::string* out_error = nullptr);

private:
	BVHBuilder bvh_;
};

} // namespace dg4
