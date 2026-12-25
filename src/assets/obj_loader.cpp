#include "assets/obj_loader.hpp"

#include <cstdio>
#include <cstdlib>
#ifndef __wasm__
#include <fstream>
#endif
#include <sstream>

namespace dg4 {

namespace {

inline int ResolveObjIndex(int idx, int count) {
	if (idx > 0) return idx - 1;
	if (idx < 0) return count + idx;
	return -1;
}

std::string ParentDirectory(const std::string& path) {
	const size_t pos = path.find_last_of("/\\");
	return (pos == std::string::npos) ? std::string() : path.substr(0, pos + 1);
}

void ParseMtlStream(std::istream& file, std::vector<ObjMaterialDef>& materials,
	std::unordered_map<std::string, int32_t>& name_to_id) {
	int32_t current = -1;
	std::string line;
	while (std::getline(file, line)) {
		if (line.empty() || line[0] == '#') continue;
		std::istringstream iss(line);
		std::string key;
		iss >> key;
		if (key == "newmtl") {
			std::string name;
			iss >> name;
			if (!name.empty()) {
				current = static_cast<int32_t>(materials.size());
				ObjMaterialDef def;
				def.name = name;
				materials.push_back(def);
				name_to_id[name] = current;
			}
		} else if (current >= 0) {
			ObjMaterialDef& m = materials[static_cast<size_t>(current)];
			if (key == "Ka") {
				iss >> m.ambient.x >> m.ambient.y >> m.ambient.z;
			} else if (key == "Kd") {
				iss >> m.diffuse.x >> m.diffuse.y >> m.diffuse.z;
			} else if (key == "Ks") {
				iss >> m.specular.x >> m.specular.y >> m.specular.z;
			} else if (key == "Ns") {
				iss >> m.specular_exp;
			} else if (key == "d") {
				iss >> m.alpha;
			} else if (key == "Tr") {
				float tr = 0.0f;
				if (iss >> tr) m.alpha = 1.0f - tr;
			} else if (key == "map_Kd") {
				iss >> m.diffuse_map;
			}
		}
	}
}

#ifndef __wasm__
void ParseMtlFile(const std::string& path, std::vector<ObjMaterialDef>& materials,
	std::unordered_map<std::string, int32_t>& name_to_id) {
	std::ifstream file(path);
	if (!file) return;
	ParseMtlStream(file, materials, name_to_id);
}
#endif

struct FaceCorner {
	int v = -1;
	int vt = -1;
	int vn = -1;
};

FaceCorner ParseFaceToken(const std::string& tok, int v_count, int vt_count, int vn_count) {
	FaceCorner fc;
	const size_t s1 = tok.find('/');
	if (s1 == std::string::npos) {
		fc.v = ResolveObjIndex(std::atoi(tok.c_str()), v_count);
		return fc;
	}
	fc.v = ResolveObjIndex(std::atoi(tok.substr(0, s1).c_str()), v_count);
	const size_t s2 = tok.find('/', s1 + 1);
	if (s2 == std::string::npos) {
		if (s1 + 1 < tok.size()) {
			fc.vt = ResolveObjIndex(std::atoi(tok.substr(s1 + 1).c_str()), vt_count);
		}
		return fc;
	}
	if (s2 > s1 + 1) {
		fc.vt = ResolveObjIndex(std::atoi(tok.substr(s1 + 1, s2 - s1 - 1).c_str()), vt_count);
	}
	if (s2 + 1 < tok.size()) {
		fc.vn = ResolveObjIndex(std::atoi(tok.substr(s2 + 1).c_str()), vn_count);
	}
	return fc;
}

bool ParseObjStream(
	std::istream& file,
	const std::string& dir,
	std::string_view mem_mtl_text,
	bool use_mem_mtl,
	ObjMesh& out_mesh,
	int32_t default_material_id,
	bool load_mtl) {

	out_mesh.triangles.clear();
	out_mesh.materials.clear();

	std::vector<Vec3d> positions;
	std::vector<Vec2f> uvs;
	std::vector<Vec3d> normals;
	std::unordered_map<std::string, int32_t> mtl_map;
	int32_t active_mtl = default_material_id;

	if (load_mtl && use_mem_mtl && !mem_mtl_text.empty()) {
		std::istringstream miss{ std::string(mem_mtl_text) };
		ParseMtlStream(miss, out_mesh.materials, mtl_map);
	}

	std::string line;
	std::vector<FaceCorner> face;
	while (std::getline(file, line)) {
		if (line.empty() || line[0] == '#') continue;
		std::istringstream iss(line);
		std::string key;
		iss >> key;
		if (key == "v") {
			Vec3d p;
			if (iss >> p.x >> p.y >> p.z) positions.push_back(p);
		} else if (key == "vt") {
			Vec2f uv;
			if (iss >> uv.x >> uv.y) {
				uv.y = 1.0f - uv.y; // flip V for top-to-bottom PNG texture convention
				uvs.push_back(uv);
			}
		} else if (key == "vn") {
			Vec3d n;
			if (iss >> n.x >> n.y >> n.z) normals.push_back(n);
		} else if (key == "mtllib" && load_mtl && !use_mem_mtl) {
#ifndef __wasm__
			std::string mtl_file;
			if (iss >> mtl_file) {
				ParseMtlFile(dir + mtl_file, out_mesh.materials, mtl_map);
			}
#else
			(void)dir;
#endif
		} else if (key == "usemtl" && load_mtl) {
			std::string name;
			if (iss >> name) {
				auto it = mtl_map.find(name);
				active_mtl = (it != mtl_map.end()) ? it->second : default_material_id;
			}
		} else if (key == "f") {
			face.clear();
			std::string tok;
			while (iss >> tok) {
				face.push_back(ParseFaceToken(tok,
					static_cast<int>(positions.size()),
					static_cast<int>(uvs.size()),
					static_cast<int>(normals.size())));
			}
			if (face.size() < 3) continue;
			for (size_t i = 1; i + 1 < face.size(); ++i) {
				const FaceCorner& c0 = face[0];
				const FaceCorner& c1 = face[i];
				const FaceCorner& c2 = face[i + 1];
				if (c0.v < 0 || c1.v < 0 || c2.v < 0) continue;
				const Vec2f uv0 = (c0.vt >= 0) ? uvs[static_cast<size_t>(c0.vt)] : Vec2f(0.0f);
				const Vec2f uv1 = (c1.vt >= 0) ? uvs[static_cast<size_t>(c1.vt)] : Vec2f(0.0f);
				const Vec2f uv2 = (c2.vt >= 0) ? uvs[static_cast<size_t>(c2.vt)] : Vec2f(0.0f);
				Triangle tri(
					positions[static_cast<size_t>(c0.v)],
					positions[static_cast<size_t>(c1.v)],
					positions[static_cast<size_t>(c2.v)],
					active_mtl,
					uv0, uv1, uv2,
					1.0f);
				if (c0.vn >= 0 && c1.vn >= 0 && c2.vn >= 0) {
					const Vec3d geom_n = Cross(tri.v[1] - tri.v[0], tri.v[2] - tri.v[0]);
					Vec3d n0 = normals[static_cast<size_t>(c0.vn)];
					Vec3d n1 = normals[static_cast<size_t>(c1.vn)];
					Vec3d n2 = normals[static_cast<size_t>(c2.vn)];
					if (Dot(n0 + n1 + n2, geom_n) > 0.0) {
						tri.SetNormals(n0, n1, n2);
					}
				}
				out_mesh.triangles.push_back(tri);
			}
		}
	}

	return !out_mesh.triangles.empty();
}

} // namespace

bool LoadObjFile(
	const std::string& path,
	ObjMesh& out_mesh,
	int32_t default_material_id,
	bool load_mtl,
	std::string* out_error) {
#ifdef __wasm__
	(void)out_mesh; (void)default_material_id; (void)load_mtl;
	if (out_error) *out_error = "filesystem disabled on wasm: " + path;
	return false;
#else
	std::ifstream file(path);
	if (!file) {
		if (out_error) *out_error = "cannot open OBJ file: " + path;
		return false;
	}
	return ParseObjStream(file, ParentDirectory(path), {}, false, out_mesh, default_material_id, load_mtl);
#endif
}

bool LoadObjFromMemory(
	std::string_view obj_text,
	std::string_view mtl_text,
	ObjMesh& out_mesh,
	int32_t default_material_id,
	bool load_mtl,
	std::string* out_error) {
	if (obj_text.empty()) {
		if (out_error) *out_error = "empty OBJ buffer";
		return false;
	}
	std::istringstream iss{ std::string(obj_text) };
	const bool ok = ParseObjStream(iss, {}, mtl_text, true, out_mesh, default_material_id, load_mtl);
	if (!ok && out_error) *out_error = "OBJ buffer produced zero triangles";
	return ok;
}

} // namespace dg4
