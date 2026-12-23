#pragma once

#include "assets/mesh_primitives.hpp"
#include "assets/obj_loader.hpp"
#include "core/math.hpp"
#include "render/render_scene.hpp"

#include <algorithm>
#include <filesystem>
#include <string>
#include <vector>

namespace dg4 {

// Static 3D prop (e.g. GasStation, OreProcessingZone, surface stations) with pre-transformed world triangles.
class StaticProp {
public:
	bool LoadFromObj(const std::string& path, const Mat4d& world_transform,
		int32_t default_material_id = 0, std::string* out_error = nullptr,
		RenderScene* scene = nullptr, bool load_mtl = false) {
		ObjMesh mesh;
		if (!LoadObjFile(path, mesh, default_material_id, load_mtl && scene != nullptr, out_error)) {
			return false;
		}

		std::vector<int32_t> mtl_ids;
		if (load_mtl && scene != nullptr && !mesh.materials.empty()) {
			namespace fs = std::filesystem;
			const fs::path obj_dir = fs::path(path).parent_path();
			const std::string prefix = "prop_" + fs::path(path).stem().string() + "_";
			mtl_ids.reserve(mesh.materials.size());
			for (size_t i = 0; i < mesh.materials.size(); ++i) {
				const ObjMaterialDef& src = mesh.materials[i];
				Material dst;
				dst.diffuse = src.diffuse;
				dst.ambient = (Length(src.ambient) > 1e-4f) ? src.ambient : (src.diffuse * 0.45f);
				dst.specular = src.specular;
				dst.specular_exp = std::max(1.0f, src.specular_exp);
				dst.alpha = Clamp(src.alpha, 0.05f, 1.0f);
				if (!src.diffuse_map.empty()) {
					dst.diffuse_texture = scene->LoadTexture((obj_dir / src.diffuse_map).string());
				}
				mtl_ids.push_back(scene->RegisterMaterial(prefix + src.name, dst));
			}
		}

		world_triangles_.clear();
		world_triangles_.reserve(mesh.triangles.size());
		for (const Triangle& local_t : mesh.triangles) {
			Triangle t = local_t.Transformed(world_transform);
			if (!mtl_ids.empty() && local_t.material_id >= 0 &&
			    static_cast<size_t>(local_t.material_id) < mtl_ids.size()) {
				t.material_id = mtl_ids[static_cast<size_t>(local_t.material_id)];
			} else {
				t.material_id = default_material_id;
			}
			world_triangles_.push_back(t);
		}
		return true;
	}

	void EmitTriangles(std::vector<Triangle>& dst) const {
		dst.insert(dst.end(), world_triangles_.begin(), world_triangles_.end());
	}

	size_t TriangleCount() const { return world_triangles_.size(); }

private:
	std::vector<Triangle> world_triangles_;
};

} // namespace dg4
