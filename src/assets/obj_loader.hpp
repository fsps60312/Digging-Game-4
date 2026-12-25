#pragma once

#include "assets/mesh_primitives.hpp"
#include "core/math.hpp"

#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace dg4 {

struct ObjMaterialDef {
	std::string name;
	Vec3f ambient{ 0.125f, 0.435f, 0.25f };
	Vec3f diffuse{ 0.25f, 0.87f, 0.5f };
	Vec3f specular{ 0.3f, 0.3f, 0.3f };
	float specular_exp = 20.0f;
	float alpha = 1.0f;
	std::string diffuse_map;
};

struct ObjMesh {
	std::vector<Triangle> triangles;
	std::vector<ObjMaterialDef> materials;
};

// Loads a Wavefront OBJ (and optionally its referenced MTL library).
// If `load_mtl` is false, all triangles get material_id = default_material_id (matching CSRT's GasStation look).
bool LoadObjFile(
	const std::string& path,
	ObjMesh& out_mesh,
	int32_t default_material_id = 0,
	bool load_mtl = false,
	std::string* out_error = nullptr);

// Loads a Wavefront OBJ (and optional MTL text) directly from in-memory buffers (used by WebAssembly).
bool LoadObjFromMemory(
	std::string_view obj_text,
	std::string_view mtl_text,
	ObjMesh& out_mesh,
	int32_t default_material_id = 0,
	bool load_mtl = false,
	std::string* out_error = nullptr);

} // namespace dg4
