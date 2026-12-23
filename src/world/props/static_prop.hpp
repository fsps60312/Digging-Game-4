#pragma once

#include "assets/mesh_primitives.hpp"
#include "assets/obj_loader.hpp"
#include "core/math.hpp"

#include <string>
#include <vector>

namespace dg4 {

// Static 3D prop (e.g. GasStation, future surface stations) with pre-transformed world triangles.
class StaticProp {
public:
	bool LoadFromObj(const std::string& path, const Mat4d& world_transform,
		int32_t default_material_id = 0, std::string* out_error = nullptr) {
		ObjMesh mesh;
		if (!LoadObjFile(path, mesh, default_material_id, false, out_error)) {
			return false;
		}
		world_triangles_.clear();
		EmitTransformedTriangles(world_triangles_, mesh.triangles, world_transform);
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
