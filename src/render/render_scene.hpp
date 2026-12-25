#pragma once

#include "assets/mesh_primitives.hpp"
#include "core/constants.hpp"
#include "core/math.hpp"
#include "render/sky_model.hpp"

#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>

namespace dg4 {

struct Material {
	Vec3f ambient{ 0.125f, 0.435f, 0.25f };
	Vec3f diffuse{ 0.25f, 0.87f, 0.5f };
	Vec3f specular{ 0.3f, 0.3f, 0.3f };
	float specular_exp = 20.0f;
	Vec3i diffuse_texture{ -1, -1, -1 }; // (width, height, start_offset); z == -1 => untextured
	float alpha = 1.0f;
	bool bilinear_filter = false; // false = crisp nearest (pixel-art blocks), true = bilinear (terrain/livery)
};

struct PointLight {
	Vec3d position{ 0.0, 0.0, 0.0 };
	double power = 100.0;
};

struct CameraState {
	Vec3d position{ 0.0, 0.0, 30.0 };
	Vec3d direction{ 0.0, 0.0, -1.0 };
	Vec3d up{ 0.0, 1.0, 0.0 };
	double fov = 60.0 * constants::kDegToRad;
};

// GPU std430 layout structs (verified via static_assert)
struct TriangleGeomData {
	Vec3f v0;
	Vec3f e1;
	Vec3f e2;
};
static_assert(sizeof(TriangleGeomData) == 36, "TriangleGeomData must be 36 bytes");

struct alignas(16) TriangleAttrData {
	Vec2f uv0;
	Vec2f uv1;
	Vec2f uv2;
	int32_t material_id = 0;
	float alpha_scale = 1.0f;
	Vec4f n0{ 0.0f, 0.0f, 0.0f, 0.0f }; // xyz = smooth normal at v0, w = 1.0 if smooth normals active else 0.0
	Vec4f n1{ 0.0f, 0.0f, 0.0f, 0.0f }; // xyz = smooth normal at v1
	Vec4f n2{ 0.0f, 0.0f, 0.0f, 0.0f }; // xyz = smooth normal at v2
};
static_assert(sizeof(TriangleAttrData) == 80, "TriangleAttrData must be 80 bytes");

struct alignas(16) GpuMaterialData {
	Vec3f ambient;
	float tex_filter = 0.0f; // 0.0 = nearest-neighbor, 1.0 = bilinear (occupies former std430 _pad0)
	Vec3f diffuse;
	float _pad1 = 0.0f;
	Vec3f specular;
	float specular_exp = 20.0f;
	Vec3i diffuse_texture{ -1, -1, -1 };
	float alpha = 1.0f;
};
static_assert(sizeof(GpuMaterialData) == 64, "GpuMaterialData must be 64 bytes");

// Owns persistent material & texture tables + per-frame triangle/light/camera snapshot.
// Zero OpenGL dependencies so it can be shared between game, asset viewers, and headless tests.
class RenderScene {
public:
	RenderScene();

	// Persistent resource registry
	int32_t RegisterMaterial(const std::string& name, const Material& mtl);
	int32_t FindMaterial(const std::string& name) const;
	Vec3i LoadTexture(const std::string& path);
	Vec3i FindTexture(const std::string& name) const {
		auto it = texture_infos_.find(name);
		return (it != texture_infos_.end()) ? it->second : Vec3i(-1, -1, -1);
	}
	// Registers or updates an in-memory RGBA32F procedural texture in the atlas.
	Vec3i RegisterProceduralTexture(const std::string& name, int width, int height, const std::vector<Vec4f>& pixels);

	// Per-frame scene assembly
	void BeginFrame();
	std::vector<Triangle>& Triangles() { return triangles_; }
	const std::vector<Triangle>& Triangles() const { return triangles_; }

	void AddLight(const PointLight& light) { lights_.push_back(light); }
	const std::vector<PointLight>& Lights() const { return lights_; }

	CameraState& Camera() { return camera_; }
	const CameraState& Camera() const { return camera_; }

	// Procedural sky / far landscape / day-night state (persists across BeginFrame; disabled by default)
	SkyState& Sky() { return sky_; }
	const SkyState& Sky() const { return sky_; }

	const std::vector<Material>& Materials() const { return materials_; }
	const std::vector<Vec4f>& TexturePixels() const { return texture_pixels_; }
	uint64_t TextureVersion() const { return texture_version_; }

	// Pack GPU buffers (reuses internal vectors to avoid per-frame allocations)
	void PackGpuBuffers(
		std::vector<TriangleGeomData>& out_geom,
		std::vector<TriangleAttrData>& out_attr,
		std::vector<GpuMaterialData>& out_materials,
		std::vector<uint32_t>& out_lights) const;

private:
	std::vector<Material> materials_;
	std::unordered_map<std::string, int32_t> material_ids_;

	std::vector<Vec4f> texture_pixels_;
	std::unordered_map<std::string, Vec3i> texture_infos_;
	uint64_t texture_version_ = 0;

	std::vector<Triangle> triangles_;
	std::vector<PointLight> lights_;
	CameraState camera_;
	SkyState sky_;
};

} // namespace dg4
