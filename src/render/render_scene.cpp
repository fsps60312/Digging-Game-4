#include "render/render_scene.hpp"

#include "assets/png_decoder.hpp"
#include "core/log.hpp"

namespace dg4 {

RenderScene::RenderScene() {
	// Material 0: default fallback material (matches CSRT's GasStation translucent teal look)
	Material def;
	def.alpha = 0.5f;
	materials_.push_back(def);
	material_ids_["default"] = 0;
}

int32_t RenderScene::RegisterMaterial(const std::string& name, const Material& mtl) {
	auto it = material_ids_.find(name);
	if (it != material_ids_.end()) {
		materials_[static_cast<size_t>(it->second)] = mtl;
		return it->second;
	}
	const int32_t id = static_cast<int32_t>(materials_.size());
	materials_.push_back(mtl);
	material_ids_[name] = id;
	return id;
}

int32_t RenderScene::FindMaterial(const std::string& name) const {
	auto it = material_ids_.find(name);
	return (it != material_ids_.end()) ? it->second : 0;
}

Vec3i RenderScene::LoadTexture(const std::string& path) {
	auto it = texture_infos_.find(path);
	if (it != texture_infos_.end()) return it->second;

	ImageRgba8 img;
	std::string err;
	if (!LoadPngFile(path, img, &err)) {
		DG4_LOG_WARN("ASSET", "Failed to load texture '", path, "': ", err, " (using procedural fallback)");
		// 2x2 magenta/black fallback checkerboard
		const int32_t base = static_cast<int32_t>(texture_pixels_.size());
		texture_pixels_.push_back(Vec4f(1.0f, 0.0f, 1.0f, 1.0f));
		texture_pixels_.push_back(Vec4f(0.1f, 0.1f, 0.1f, 1.0f));
		texture_pixels_.push_back(Vec4f(0.1f, 0.1f, 0.1f, 1.0f));
		texture_pixels_.push_back(Vec4f(1.0f, 0.0f, 1.0f, 1.0f));
		++texture_version_;
		const Vec3i info(2, 2, base);
		texture_infos_[path] = info;
		return info;
	}

	const int32_t base = static_cast<int32_t>(texture_pixels_.size());
	const size_t pixel_count = static_cast<size_t>(img.width) * static_cast<size_t>(img.height);
	texture_pixels_.reserve(texture_pixels_.size() + pixel_count);
	for (size_t i = 0; i < pixel_count; ++i) {
		texture_pixels_.emplace_back(
			static_cast<float>(img.pixels[i * 4 + 0]) / 255.0f,
			static_cast<float>(img.pixels[i * 4 + 1]) / 255.0f,
			static_cast<float>(img.pixels[i * 4 + 2]) / 255.0f,
			static_cast<float>(img.pixels[i * 4 + 3]) / 255.0f
		);
	}
	++texture_version_;
	const Vec3i info(static_cast<int32_t>(img.width), static_cast<int32_t>(img.height), base);
	texture_infos_[path] = info;
	DG4_LOG_INFO("ASSET", "Loaded texture '", path, "' (", img.width, "x", img.height, ", atlas_offset=", base, ")");
	return info;
}

Vec3i RenderScene::RegisterProceduralTexture(
	const std::string& name, int width, int height, const std::vector<Vec4f>& pixels) {
	if (width <= 0 || height <= 0 || pixels.size() != static_cast<size_t>(width) * static_cast<size_t>(height)) {
		return Vec3i(-1, -1, -1);
	}
	auto it = texture_infos_.find(name);
	if (it != texture_infos_.end() && it->second.x == width && it->second.y == height) {
		const size_t base = static_cast<size_t>(it->second.z);
		for (size_t i = 0; i < pixels.size(); ++i) {
			texture_pixels_[base + i] = pixels[i];
		}
		++texture_version_;
		return it->second;
	}
	const int32_t base = static_cast<int32_t>(texture_pixels_.size());
	texture_pixels_.insert(texture_pixels_.end(), pixels.begin(), pixels.end());
	++texture_version_;
	const Vec3i info(width, height, base);
	texture_infos_[name] = info;
	return info;
}

void RenderScene::BeginFrame() {
	triangles_.clear();
	lights_.clear();
}

void RenderScene::PackGpuBuffers(
	std::vector<TriangleGeomData>& out_geom,
	std::vector<TriangleAttrData>& out_attr,
	std::vector<GpuMaterialData>& out_materials,
	std::vector<uint32_t>& out_lights) const {

	const size_t tri_n = triangles_.size();
	out_geom.resize(tri_n);
	out_attr.resize(tri_n);
	for (size_t i = 0; i < tri_n; ++i) {
		const Triangle& t = triangles_[i];
		const Vec3f v0(t.v[0]);
		const Vec3f v1(t.v[1]);
		const Vec3f v2(t.v[2]);
		out_geom[i].v0 = v0;
		out_geom[i].e1 = v1 - v0;
		out_geom[i].e2 = v2 - v0;
		out_attr[i].uv0 = t.uv[0];
		out_attr[i].uv1 = t.uv[1];
		out_attr[i].uv2 = t.uv[2];
		out_attr[i].material_id = t.material_id;
		out_attr[i].alpha_scale = t.alpha_scale;
		if (t.has_normals) {
			out_attr[i].n0 = Vec4f(static_cast<float>(t.n[0].x), static_cast<float>(t.n[0].y), static_cast<float>(t.n[0].z), 1.0f);
			out_attr[i].n1 = Vec4f(static_cast<float>(t.n[1].x), static_cast<float>(t.n[1].y), static_cast<float>(t.n[1].z), 0.0f);
			out_attr[i].n2 = Vec4f(static_cast<float>(t.n[2].x), static_cast<float>(t.n[2].y), static_cast<float>(t.n[2].z), 0.0f);
		} else {
			out_attr[i].n0 = Vec4f(0.0f);
			out_attr[i].n1 = Vec4f(0.0f);
			out_attr[i].n2 = Vec4f(0.0f);
		}
	}

	out_materials.resize(materials_.size());
	for (size_t i = 0; i < materials_.size(); ++i) {
		const Material& m = materials_[i];
		GpuMaterialData& g = out_materials[i];
		g.ambient = m.ambient;
		g.tex_filter = m.bilinear_filter ? 1.0f : 0.0f;
		g.diffuse = m.diffuse;
		g.specular = m.specular;
		g.specular_exp = m.specular_exp;
		g.diffuse_texture = m.diffuse_texture;
		g.alpha = m.alpha;
	}

	out_lights.clear();
	out_lights.reserve(4 + lights_.size() * 4);
	out_lights.push_back(static_cast<uint32_t>(lights_.size()));
	out_lights.push_back(0u);
	out_lights.push_back(0u);
	out_lights.push_back(0u);
	for (const PointLight& l : lights_) {
		out_lights.push_back(FloatBitsToUint(static_cast<float>(l.position.x)));
		out_lights.push_back(FloatBitsToUint(static_cast<float>(l.position.y)));
		out_lights.push_back(FloatBitsToUint(static_cast<float>(l.position.z)));
		out_lights.push_back(FloatBitsToUint(static_cast<float>(l.power)));
	}
}

} // namespace dg4
