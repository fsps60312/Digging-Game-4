#pragma once

#include "assets/mesh_primitives.hpp"
#include "assets/obj_loader.hpp"
#include "core/math.hpp"
#include "render/render_scene.hpp"

#include <algorithm>
#include <cfloat>
#include <filesystem>
#include <string>
#include <vector>

namespace dg4 {

// Static 3D prop (surface stations) with pre-transformed world triangles and XY frustum bounds.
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
				// Some Blender MTL exports set Ka = (1, 1, 1) unconditionally; fall back to scaled diffuse
				// so shadowed surfaces keep natural color instead of blowing out to pure white.
				const bool white_ka = (src.ambient.x >= 0.99f && src.ambient.y >= 0.99f && src.ambient.z >= 0.99f);
				dst.ambient = (!white_ka && Length(src.ambient) > 1e-4f) ? src.ambient : (src.diffuse * 0.45f);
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
		min_x_ = min_y_ = DBL_MAX;
		max_x_ = max_y_ = -DBL_MAX;
		for (const Triangle& local_t : mesh.triangles) {
			Triangle t = local_t.Transformed(world_transform);
			if (!mtl_ids.empty() && local_t.material_id >= 0 &&
			    static_cast<size_t>(local_t.material_id) < mtl_ids.size()) {
				t.material_id = mtl_ids[static_cast<size_t>(local_t.material_id)];
			} else {
				t.material_id = default_material_id;
			}
			for (int k = 0; k < 3; ++k) {
				min_x_ = std::min(min_x_, t.v[k].x);
				max_x_ = std::max(max_x_, t.v[k].x);
				min_y_ = std::min(min_y_, t.v[k].y);
				max_y_ = std::max(max_y_, t.v[k].y);
			}
			world_triangles_.push_back(t);
		}
		return true;
	}

	bool OverlapsXY(double x_min, double x_max, double y_min, double y_max) const {
		if (world_triangles_.empty()) return false;
		return !(max_x_ < x_min || min_x_ > x_max || max_y_ < y_min || min_y_ > y_max);
	}

	void EmitTriangles(std::vector<Triangle>& dst) const {
		dst.insert(dst.end(), world_triangles_.begin(), world_triangles_.end());
	}

	size_t TriangleCount() const { return world_triangles_.size(); }

private:
	std::vector<Triangle> world_triangles_;
	double min_x_ = DBL_MAX;
	double max_x_ = -DBL_MAX;
	double min_y_ = DBL_MAX;
	double max_y_ = -DBL_MAX;
};

} // namespace dg4
