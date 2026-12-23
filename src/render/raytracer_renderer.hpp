#pragma once

#include "render/bvh_builder.hpp"
#include "render/gl_loader.hpp"
#include "render/hud_overlay.hpp"
#include "render/render_scene.hpp"
#include "render/shader.hpp"

#include <cstdint>
#include <string>
#include <vector>

namespace dg4 {

struct RenderStats {
	int32_t triangle_count = 0;
	int32_t bvh4_node_count = 0;
	int32_t light_count = 0;
};

// OpenGL 4.3 Compute Shader BVH4 Ray Tracer + fullscreen blit renderer.
// Reusable by both the game and standalone asset viewers.
class RaytracerRenderer {
public:
	RaytracerRenderer() = default;
	~RaytracerRenderer();

	RaytracerRenderer(const RaytracerRenderer&) = delete;
	RaytracerRenderer& operator=(const RaytracerRenderer&) = delete;

	bool Init(int width, int height, const std::string& shader_dir = "shaders", std::string* out_error = nullptr);
	void Shutdown();
	void Resize(int width, int height);

	RenderStats Render(RenderScene& scene, uint32_t frame_random_seed);

	// Set or clear (empty string) the crisp on-screen HUD text overlay composited during blit.
	void SetOverlayText(const std::string& text) { overlay_.SetText(text); }
	bool HasOverlay() const { return !overlay_.Empty(); }

	BVHBuilder& Bvh() { return bvh_; }

private:
	void AllocateOutputTexture(int width, int height);

	int width_ = 0;
	int height_ = 0;

	ShaderProgram compute_shader_;
	ShaderProgram blit_shader_;
	BVHBuilder bvh_;

	GLuint compute_texture_ = 0;
	GLuint overlay_texture_ = 0;
	GLuint fullscreen_vao_ = 0;

	GLuint tri_geom_ssbo_ = 0;
	GLuint tri_attr_ssbo_ = 0;
	GLuint materials_ssbo_ = 0;
	GLuint textures_ssbo_ = 0;
	GLuint lights_ssbo_ = 0;
	GLuint bvh_ssbo_ = 0;

	uint64_t uploaded_texture_version_ = UINT64_MAX;
	uint64_t uploaded_overlay_version_ = UINT64_MAX;
	HudOverlay overlay_;

	// Persistent CPU staging buffers (zero per-frame heap churn)
	std::vector<TriangleGeomData> staged_geom_;
	std::vector<TriangleAttrData> staged_attr_;
	std::vector<GpuMaterialData> staged_materials_;
	std::vector<uint32_t> staged_lights_;
};

} // namespace dg4
