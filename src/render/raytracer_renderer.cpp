#include "render/raytracer_renderer.hpp"

#include "core/constants.hpp"
#include "core/log.hpp"

#include <algorithm>
#include <cassert>
#include <cmath>

namespace dg4 {

RaytracerRenderer::~RaytracerRenderer() {
	Shutdown();
}

bool RaytracerRenderer::Init(int width, int height, const std::string& shader_dir, std::string* out_error) {
	Shutdown();

	if (!compute_shader_.LoadCompute(shader_dir + "/raytrace.comp", out_error)) {
		return false;
	}
	if (!blit_shader_.LoadGraphics(shader_dir + "/blit.vert", shader_dir + "/blit.frag", out_error)) {
		Shutdown();
		return false;
	}

	gl::GenVertexArrays(1, &fullscreen_vao_);
	gl::GenBuffers(1, &tri_geom_ssbo_);
	gl::GenBuffers(1, &tri_attr_ssbo_);
	gl::GenBuffers(1, &materials_ssbo_);
	gl::GenBuffers(1, &textures_ssbo_);
	gl::GenBuffers(1, &lights_ssbo_);
	gl::GenBuffers(1, &bvh_ssbo_);

	glGenTextures(1, &compute_texture_);
	AllocateOutputTexture(width, height);

	glGenTextures(1, &overlay_texture_);
	gl::ActiveTexture(gl::kTexture1);
	glBindTexture(GL_TEXTURE_2D, overlay_texture_);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, gl::kClampToEdge);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, gl::kClampToEdge);
	const uint8_t zero_px[4] = { 0, 0, 0, 0 };
	glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
	glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, 1, 1, 0, GL_RGBA, GL_UNSIGNED_BYTE, zero_px);
	gl::ActiveTexture(gl::kTexture0);

	uploaded_texture_version_ = UINT64_MAX;
	uploaded_overlay_version_ = UINT64_MAX;
	gl::CheckErrors("RaytracerRenderer::Init");
	DG4_LOG_INFO("RENDER", "RaytracerRenderer initialized (", width_, "x", height_, ", shaders='", shader_dir, "')");
	return true;
}

void RaytracerRenderer::Shutdown() {
	compute_shader_.Destroy();
	blit_shader_.Destroy();
	if (compute_texture_ != 0) {
		glDeleteTextures(1, &compute_texture_);
		compute_texture_ = 0;
	}
	if (overlay_texture_ != 0) {
		glDeleteTextures(1, &overlay_texture_);
		overlay_texture_ = 0;
	}
	if (fullscreen_vao_ != 0 && gl::DeleteVertexArrays) {
		gl::DeleteVertexArrays(1, &fullscreen_vao_);
		fullscreen_vao_ = 0;
	}
	if (gl::DeleteBuffers) {
		const GLuint bufs[6] = {
			tri_geom_ssbo_, tri_attr_ssbo_, materials_ssbo_,
			textures_ssbo_, lights_ssbo_, bvh_ssbo_
		};
		for (GLuint b : bufs) {
			if (b != 0) gl::DeleteBuffers(1, &b);
		}
	}
	tri_geom_ssbo_ = tri_attr_ssbo_ = materials_ssbo_ = 0;
	textures_ssbo_ = lights_ssbo_ = bvh_ssbo_ = 0;
	width_ = height_ = 0;
}

void RaytracerRenderer::AllocateOutputTexture(int width, int height) {
	width_ = std::max(1, width);
	height_ = std::max(1, height);
	gl::ActiveTexture(gl::kTexture0);
	glBindTexture(gl::kTextureRectangle, compute_texture_);
	glTexParameteri(gl::kTextureRectangle, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
	glTexParameteri(gl::kTextureRectangle, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
	glTexImage2D(gl::kTextureRectangle, 0, gl::kRgba16f, width_, height_, 0, GL_RGBA, GL_FLOAT, nullptr);
}

void RaytracerRenderer::Resize(int width, int height) {
	if (width <= 0 || height <= 0) return;
	if (width == width_ && height == height_) return;
	if (compute_texture_ != 0) {
		DG4_LOG_INFO("RENDER", "Resizing render target: ", width_, "x", height_, " -> ", width, "x", height);
		AllocateOutputTexture(width, height);
		gl::CheckErrors("RaytracerRenderer::Resize");
	}
}

RenderStats RaytracerRenderer::Render(RenderScene& scene, uint32_t frame_random_seed) {
	// 1. Build SAH/SBVH -> 64B FP16 BVH4 (reorders scene.Triangles() into leaf order)
	bvh_.Build(scene.Triangles());
#ifndef NDEBUG
	if (!scene.Triangles().empty()) {
		int d2 = 0, d4 = 0;
		assert(bvh_.VerifyBVH2(scene.Triangles().size(), d2));
		assert(bvh_.VerifyBVH4(scene.Triangles().size(), d4));
	}
#endif

	// 2. Pack & upload per-frame SSBOs
	scene.PackGpuBuffers(staged_geom_, staged_attr_, staged_materials_, staged_lights_);

	gl::BindBuffer(gl::kShaderStorageBuffer, tri_geom_ssbo_);
	gl::BufferData(gl::kShaderStorageBuffer,
		static_cast<gl::GLsizeiptr_t>(sizeof(TriangleGeomData) * staged_geom_.size()),
		staged_geom_.empty() ? nullptr : staged_geom_.data(), gl::kStreamDraw);

	gl::BindBuffer(gl::kShaderStorageBuffer, tri_attr_ssbo_);
	gl::BufferData(gl::kShaderStorageBuffer,
		static_cast<gl::GLsizeiptr_t>(sizeof(TriangleAttrData) * staged_attr_.size()),
		staged_attr_.empty() ? nullptr : staged_attr_.data(), gl::kStreamDraw);

	gl::BindBuffer(gl::kShaderStorageBuffer, materials_ssbo_);
	gl::BufferData(gl::kShaderStorageBuffer,
		static_cast<gl::GLsizeiptr_t>(sizeof(GpuMaterialData) * staged_materials_.size()),
		staged_materials_.empty() ? nullptr : staged_materials_.data(), gl::kStreamDraw);

	gl::BindBuffer(gl::kShaderStorageBuffer, lights_ssbo_);
	gl::BufferData(gl::kShaderStorageBuffer,
		static_cast<gl::GLsizeiptr_t>(sizeof(uint32_t) * staged_lights_.size()),
		staged_lights_.empty() ? nullptr : staged_lights_.data(), gl::kStreamDraw);

	const auto& bvh4 = bvh_.Nodes4();
	gl::BindBuffer(gl::kShaderStorageBuffer, bvh_ssbo_);
	gl::BufferData(gl::kShaderStorageBuffer,
		static_cast<gl::GLsizeiptr_t>(sizeof(BVH4NodeData) * bvh4.size()),
		bvh4.empty() ? nullptr : bvh4.data(), gl::kStreamDraw);

	// Only re-upload flattened texture atlas when a new texture was registered
	if (scene.TextureVersion() != uploaded_texture_version_) {
		const auto& tex = scene.TexturePixels();
		gl::BindBuffer(gl::kShaderStorageBuffer, textures_ssbo_);
		gl::BufferData(gl::kShaderStorageBuffer,
			static_cast<gl::GLsizeiptr_t>(sizeof(Vec4f) * tex.size()),
			tex.empty() ? nullptr : tex.data(), gl::kStaticDraw);
		uploaded_texture_version_ = scene.TextureVersion();
	}

	gl::BindBufferBase(gl::kShaderStorageBuffer, 0, tri_geom_ssbo_);
	gl::BindBufferBase(gl::kShaderStorageBuffer, 1, materials_ssbo_);
	gl::BindBufferBase(gl::kShaderStorageBuffer, 2, textures_ssbo_);
	gl::BindBufferBase(gl::kShaderStorageBuffer, 3, lights_ssbo_);
	gl::BindBufferBase(gl::kShaderStorageBuffer, 4, bvh_ssbo_);
	gl::BindBufferBase(gl::kShaderStorageBuffer, 5, tri_attr_ssbo_);

	// 3. Dispatch compute ray tracer
	compute_shader_.Use();
	const CameraState& cam = scene.Camera();
	const Vec3d dir_norm = SafeNormalize(cam.direction, Vec3d(0.0, 0.0, -1.0));
	const Vec3d up_norm = SafeNormalize(cam.up, Vec3d(0.0, 1.0, 0.0));
	gl::Uniform3f(compute_shader_.Uniform("eye"),
		static_cast<float>(cam.position.x), static_cast<float>(cam.position.y), static_cast<float>(cam.position.z));
	gl::Uniform3f(compute_shader_.Uniform("view"),
		static_cast<float>(dir_norm.x), static_cast<float>(dir_norm.y), static_cast<float>(dir_norm.z));
	gl::Uniform3f(compute_shader_.Uniform("up"),
		static_cast<float>(up_norm.x), static_cast<float>(up_norm.y), static_cast<float>(up_norm.z));
	gl::Uniform1f(compute_shader_.Uniform("fov"), static_cast<float>(cam.fov));
	gl::Uniform1i(compute_shader_.Uniform("tri_num"), static_cast<int>(scene.Triangles().size()));
	gl::Uniform1ui(compute_shader_.Uniform("initial_random_seed"), frame_random_seed);

	// Procedural sky / far landscape / day-night uniforms (no SSBO ABI change)
	const SkyState& sky = scene.Sky();
	gl::Uniform1i(compute_shader_.Uniform("u_sky_enabled"), sky.enabled ? 1 : 0);
	gl::Uniform3f(compute_shader_.Uniform("u_sky_sun_dir"), sky.sun_dir.x, sky.sun_dir.y, sky.sun_dir.z);
	gl::Uniform3f(compute_shader_.Uniform("u_sky_sun_color"), sky.sun_color.x, sky.sun_color.y, sky.sun_color.z);
	gl::Uniform3f(compute_shader_.Uniform("u_sky_sun_tint"), sky.sun_tint.x, sky.sun_tint.y, sky.sun_tint.z);
	gl::Uniform3f(compute_shader_.Uniform("u_sky_moon_dir"), sky.moon_dir.x, sky.moon_dir.y, sky.moon_dir.z);
	gl::Uniform3f(compute_shader_.Uniform("u_sky_moon_color"), sky.moon_color.x, sky.moon_color.y, sky.moon_color.z);
	gl::Uniform3f(compute_shader_.Uniform("u_sky_ambient"), sky.ambient.x, sky.ambient.y, sky.ambient.z);
	gl::Uniform3f(compute_shader_.Uniform("u_sky_zenith"), sky.zenith.x, sky.zenith.y, sky.zenith.z);
	gl::Uniform3f(compute_shader_.Uniform("u_sky_horizon"), sky.horizon.x, sky.horizon.y, sky.horizon.z);
	gl::Uniform3f(compute_shader_.Uniform("u_sky_cloud_color"), sky.cloud_color.x, sky.cloud_color.y, sky.cloud_color.z);
	gl::Uniform4f(compute_shader_.Uniform("u_sky_params"), sky.night, sky.cloud_time, sky.seed, 0.0f);
	gl::Uniform4f(compute_shader_.Uniform("u_sky_geom"), sky.surface_y, sky.slab_back_z, sky.ground_far_z, 0.0f);
	gl::Uniform3f(compute_shader_.Uniform("u_sky_soil_tex"),
		static_cast<float>(sky.soil_texture.x),
		static_cast<float>(sky.soil_texture.y),
		static_cast<float>(sky.soil_texture.z));
	gl::Uniform4f(compute_shader_.Uniform("u_sky_sun_sphere"),
		sky.sun_sphere.x, sky.sun_sphere.y, sky.sun_sphere.z, sky.sun_sphere.w);
	gl::Uniform4f(compute_shader_.Uniform("u_sky_sun_pose"),
		sky.sun_pose.x, sky.sun_pose.y, sky.sun_pose.z, sky.sun_pose.w);
	gl::Uniform4f(compute_shader_.Uniform("u_sky_sun_eyes"),
		sky.sun_eyes.x, sky.sun_eyes.y, sky.sun_eyes.z, sky.sun_eyes.w);
	gl::Uniform4f(compute_shader_.Uniform("u_sky_sun_face"),
		sky.sun_face.x, sky.sun_face.y, sky.sun_face.z, sky.sun_face.w);
	gl::Uniform4f(compute_shader_.Uniform("u_sky_event_a"),
		sky.sky_event_a.x, sky.sky_event_a.y, sky.sky_event_a.z, sky.sky_event_a.w);
	gl::Uniform4f(compute_shader_.Uniform("u_sky_event_b"),
		sky.sky_event_b.x, sky.sky_event_b.y, sky.sky_event_b.z, sky.sky_event_b.w);

	gl::BindImageTexture(0, compute_texture_, 0, GL_FALSE, 0, gl::kWriteOnly, gl::kRgba16f);
	const GLuint gx = static_cast<GLuint>((width_ + constants::kWorkGroupSizeX - 1) / constants::kWorkGroupSizeX);
	const GLuint gy = static_cast<GLuint>((height_ + constants::kWorkGroupSizeY - 1) / constants::kWorkGroupSizeY);
	gl::DispatchCompute(gx, gy, 1);
	gl::MemoryBarrier(gl::kShaderImageAccessBarrierBit | gl::kShaderStorageBarrierBit);
	compute_shader_.Unuse();

	// 4. Upload on-screen HUD overlay texture only when text changed
	if (!overlay_.Empty() && overlay_.Version() != uploaded_overlay_version_) {
		gl::ActiveTexture(gl::kTexture1);
		glBindTexture(GL_TEXTURE_2D, overlay_texture_);
		glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
		glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, overlay_.Width(), overlay_.Height(), 0,
			GL_RGBA, GL_UNSIGNED_BYTE, overlay_.Pixels().data());
		uploaded_overlay_version_ = overlay_.Version();
	}

	// 5. Blit compute output texture (+ optional HUD overlay) to default framebuffer
	gl::BindFramebuffer(gl::kFramebuffer, 0);
	glViewport(0, 0, width_, height_);
	blit_shader_.Use();
	gl::ActiveTexture(gl::kTexture0);
	glBindTexture(gl::kTextureRectangle, compute_texture_);
	gl::Uniform1i(blit_shader_.Uniform("u_rendered_texture"), 0);

	gl::ActiveTexture(gl::kTexture1);
	glBindTexture(GL_TEXTURE_2D, overlay_texture_);
	gl::Uniform1i(blit_shader_.Uniform("u_overlay_texture"), 1);

	if (!overlay_.Empty()) {
		const float ow = static_cast<float>(overlay_.Width());
		const float oh = static_cast<float>(overlay_.Height());
		const float fw = static_cast<float>(width_);
		const float fh = static_cast<float>(height_);
		float scale = (ow * 2.0f <= fw - 24.0f && oh * 2.0f <= fh - 24.0f) ? 2.0f : 1.0f;
		if (ow * scale > fw * 0.94f || oh * scale > fh * 0.94f) {
			scale = std::min((fw * 0.94f) / ow, (fh * 0.94f) / oh);
		}
		const float disp_w = ow * scale;
		const float disp_h = oh * scale;
		const float x0 = std::floor(0.5f * (fw - disp_w));
		const float y0 = std::floor(0.5f * (fh - disp_h));
		gl::Uniform1i(blit_shader_.Uniform("u_has_overlay"), 1);
		gl::Uniform4f(blit_shader_.Uniform("u_overlay_rect"), x0, y0, disp_w, disp_h);
	} else {
		gl::Uniform1i(blit_shader_.Uniform("u_has_overlay"), 0);
		gl::Uniform4f(blit_shader_.Uniform("u_overlay_rect"), 0.0f, 0.0f, 1.0f, 1.0f);
	}
	gl::ActiveTexture(gl::kTexture0);

	gl::BindVertexArray(fullscreen_vao_);
	glDrawArrays(GL_TRIANGLES, 0, 3);
	gl::BindVertexArray(0);
	blit_shader_.Unuse();

	return RenderStats{
		static_cast<int32_t>(scene.Triangles().size()),
		static_cast<int32_t>(bvh4.size()),
		static_cast<int32_t>(scene.Lights().size())
	};
}

} // namespace dg4
