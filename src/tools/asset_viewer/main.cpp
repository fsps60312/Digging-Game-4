#include "assets/mesh_primitives.hpp"
#include "assets/obj_loader.hpp"
#include "core/constants.hpp"
#include "core/log.hpp"
#include "core/math.hpp"
#include "core/paths.hpp"
#include "core/rng.hpp"
#include "platform/window.hpp"
#include "render/bvh_builder.hpp"
#include "render/gl_loader.hpp"
#include "render/raytracer_renderer.hpp"
#include "render/render_scene.hpp"
#include "world/particles/particle_systems.hpp"
#include "world/pod/pod.hpp"

#include <algorithm>
#include <cfloat>
#include <chrono>
#include <cmath>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <iomanip>
#include <iostream>
#include <string>
#include <vector>

namespace dg4 {
namespace {

constexpr size_t kPageSize = 10;

struct Bounds3d {
	Vec3d min{ DBL_MAX, DBL_MAX, DBL_MAX };
	Vec3d max{ -DBL_MAX, -DBL_MAX, -DBL_MAX };

	void Expand(const Vec3d& p) {
		min = Min(min, p);
		max = Max(max, p);
	}
	bool IsValid() const { return min.x <= max.x && min.y <= max.y && min.z <= max.z; }
	Vec3d Center() const { return (min + max) * 0.5; }
	Vec3d Extent() const { return max - min; }
};

enum class AssetKind {
	Pod,
	ObjModel,
	BlockGallery,
	BlockCube,
	Particles3D
};

struct AssetEntry {
	int id = 0;
	std::string slug;
	std::string name;
	std::string category;
	std::string source_path;
	AssetKind kind = AssetKind::ObjModel;

	// Cached OBJ data (loaded on demand)
	bool loaded = false;
	std::vector<Triangle> mesh_tris;
	std::vector<int32_t> mtl_scene_ids;
	bool has_mtl = false;
	Bounds3d bounds;

	// Cached block material id (for BlockCube)
	int32_t block_material_id = -1;
};

struct StudioMaterials {
	int32_t floor_light = 0;
	int32_t floor_dark = 0;
	int32_t axis_x = 0;
	int32_t axis_y = 0;
	int32_t axis_z = 0;
	int32_t bbox_wire = 0;
	int32_t nozzle = 0;
};

std::string MakeSlug(const std::string& raw) {
	std::string out;
	bool prev_dash = false;
	for (unsigned char ch : raw) {
		if (std::isalnum(ch)) {
			out.push_back(static_cast<char>(std::tolower(ch)));
			prev_dash = false;
		} else if (!out.empty() && !prev_dash) {
			out.push_back('-');
			prev_dash = true;
		}
	}
	while (!out.empty() && out.back() == '-') out.pop_back();
	return out.empty() ? std::string("asset") : out;
}

bool EqualsIgnoreCase(const std::string& a, const std::string& b) {
	if (a.size() != b.size()) return false;
	for (size_t i = 0; i < a.size(); ++i) {
		if (std::tolower(static_cast<unsigned char>(a[i])) !=
		    std::tolower(static_cast<unsigned char>(b[i]))) {
			return false;
		}
	}
	return true;
}

StudioMaterials RegisterStudioMaterials(RenderScene& scene) {
	StudioMaterials m;
	auto reg = [&](const char* name, const Vec3f& diff, const Vec3f& spec, float exp, float amb_scale = 0.45f) {
		Material mtl;
		mtl.diffuse = diff;
		mtl.ambient = diff * amb_scale;
		mtl.specular = spec;
		mtl.specular_exp = exp;
		mtl.alpha = 1.0f;
		return scene.RegisterMaterial(name, mtl);
	};
	m.floor_light = reg("viewer_floor_light", Vec3f(0.28f, 0.31f, 0.36f), Vec3f(0.18f), 28.0f);
	m.floor_dark  = reg("viewer_floor_dark",  Vec3f(0.17f, 0.20f, 0.24f), Vec3f(0.12f), 20.0f);
	m.axis_x      = reg("viewer_axis_x",      Vec3f(0.95f, 0.22f, 0.22f), Vec3f(0.25f), 24.0f, 0.65f);
	m.axis_y      = reg("viewer_axis_y",      Vec3f(0.22f, 0.92f, 0.32f), Vec3f(0.25f), 24.0f, 0.65f);
	m.axis_z      = reg("viewer_axis_z",      Vec3f(0.25f, 0.55f, 0.98f), Vec3f(0.25f), 24.0f, 0.65f);
	m.bbox_wire   = reg("viewer_bbox_wire",   Vec3f(0.96f, 0.78f, 0.24f), Vec3f(0.20f), 16.0f, 0.70f);
	m.nozzle      = reg("viewer_nozzle",      Vec3f(0.42f, 0.46f, 0.52f), Vec3f(0.45f), 40.0f, 0.50f);
	return m;
}

// Emits a genuine 3D ray-traced rod between points a and b (matching PhysicsDebugOverlay style).
void EmitRod3D(std::vector<Triangle>& dst, const Vec3d& a, const Vec3d& b, double radius, int32_t mtl) {
	const Vec3d d = b - a;
	const double len = Length(d);
	if (len < 1e-6 || radius <= 0.0) return;

	const Vec3d dir = d / len;
	const Vec3d up_ref = (std::abs(dir.y) < 0.9) ? Vec3d(0.0, 1.0, 0.0) : Vec3d(1.0, 0.0, 0.0);
	const Vec3d right = SafeNormalize(Cross(dir, up_ref), Vec3d(1.0, 0.0, 0.0)) * radius;
	const Vec3d up    = SafeNormalize(Cross(right, dir), Vec3d(0.0, 1.0, 0.0)) * radius;

	const Vec3d p0[4] = { a - right - up, a + right - up, a + right + up, a - right + up };
	const Vec3d p1[4] = { b - right - up, b + right - up, b + right + up, b - right + up };
	for (int i = 0; i < 4; ++i) {
		const int n = (i + 1) % 4;
		dst.emplace_back(p0[i], p0[n], p1[n], mtl);
		dst.emplace_back(p0[i], p1[n], p1[i], mtl);
	}
	dst.emplace_back(p0[0], p0[3], p0[2], mtl);
	dst.emplace_back(p0[0], p0[2], p0[1], mtl);
	dst.emplace_back(p1[0], p1[1], p1[2], mtl);
	dst.emplace_back(p1[0], p1[2], p1[3], mtl);
}

void EmitStudioFloor(std::vector<Triangle>& dst, double radius, const StudioMaterials& mtls) {
	const double extent = std::max(6.0, radius * 2.2);
	constexpr int kTiles = 8;
	const double step = (2.0 * extent) / static_cast<double>(kTiles);
	const double y_top = 0.0;
	const double y_bot = -std::max(0.25, radius * 0.04);

	for (int iz = 0; iz < kTiles; ++iz) {
		for (int ix = 0; ix < kTiles; ++ix) {
			const double x0 = -extent + ix * step;
			const double x1 = x0 + step;
			const double z0 = -extent + iz * step;
			const double z1 = z0 + step;
			const int32_t mtl = ((ix + iz) % 2 == 0) ? mtls.floor_light : mtls.floor_dark;
			// Top face (+Y normal, CCW viewed from +Y)
			dst.emplace_back(Vec3d(x0, y_top, z1), Vec3d(x1, y_top, z1), Vec3d(x1, y_top, z0), mtl);
			dst.emplace_back(Vec3d(x0, y_top, z1), Vec3d(x1, y_top, z0), Vec3d(x0, y_top, z0), mtl);
		}
	}
	// Thin plinth skirt around outer perimeter
	const Vec3d t0(-extent, y_top,  extent), t1( extent, y_top,  extent);
	const Vec3d t2( extent, y_top, -extent), t3(-extent, y_top, -extent);
	const Vec3d b0(-extent, y_bot,  extent), b1( extent, y_bot,  extent);
	const Vec3d b2( extent, y_bot, -extent), b3(-extent, y_bot, -extent);
	auto quad = [&](const Vec3d& a, const Vec3d& b, const Vec3d& c, const Vec3d& d) {
		dst.emplace_back(a, b, c, mtls.floor_dark);
		dst.emplace_back(a, c, d, mtls.floor_dark);
	};
	quad(b0, b1, t1, t0);
	quad(b1, b2, t2, t1);
	quad(b2, b3, t3, t2);
	quad(b3, b0, t0, t3);
	quad(b0, b3, b2, b1);
}

void EmitGizmo3D(std::vector<Triangle>& dst, const Bounds3d& box, double radius, const StudioMaterials& mtls) {
	const double axis_len = std::max(2.0, radius * 1.15);
	const double axis_r = std::max(0.03, radius * 0.012);
	const Vec3d origin(0.0, 0.02, 0.0);
	EmitRod3D(dst, origin, origin + Vec3d(axis_len, 0.0, 0.0), axis_r, mtls.axis_x);
	EmitRod3D(dst, origin, origin + Vec3d(0.0, axis_len, 0.0), axis_r, mtls.axis_y);
	EmitRod3D(dst, origin, origin + Vec3d(0.0, 0.0, axis_len), axis_r, mtls.axis_z);

	if (box.IsValid()) {
		const Vec3d mn = box.min;
		const Vec3d mx = box.max;
		const double wr = std::max(0.018, radius * 0.006);
		const Vec3d c[8] = {
			{mn.x, mn.y, mn.z}, {mx.x, mn.y, mn.z}, {mx.x, mx.y, mn.z}, {mn.x, mx.y, mn.z},
			{mn.x, mn.y, mx.z}, {mx.x, mn.y, mx.z}, {mx.x, mx.y, mx.z}, {mn.x, mx.y, mx.z}
		};
		const int edges[12][2] = {
			{0,1},{1,2},{2,3},{3,0},
			{4,5},{5,6},{6,7},{7,4},
			{0,4},{1,5},{2,6},{3,7}
		};
		for (const auto& e : edges) {
			EmitRod3D(dst, c[e[0]], c[e[1]], wr, mtls.bbox_wire);
		}
	}
}

Bounds3d ComputeBounds(const std::vector<Triangle>& tris) {
	Bounds3d b;
	for (const Triangle& t : tris) {
		b.Expand(t.v[0]);
		b.Expand(t.v[1]);
		b.Expand(t.v[2]);
	}
	return b;
}

bool EnsureAssetLoaded(AssetEntry& entry, RenderScene& scene, const std::vector<AssetEntry>& all_entries) {
	(void)all_entries;
	if (entry.loaded) return true;

	if (entry.kind == AssetKind::ObjModel) {
		ObjMesh mesh;
		std::string err;
		if (!LoadObjFile(entry.source_path, mesh, 0, true, &err)) {
			DG4_LOG_ERROR("VIEWER", "Failed to load OBJ '", entry.source_path, "': ", err);
			return false;
		}
		namespace fs = std::filesystem;
		const fs::path obj_dir = fs::path(entry.source_path).parent_path();

		entry.has_mtl = !mesh.materials.empty();
		entry.mtl_scene_ids.clear();
		entry.mtl_scene_ids.reserve(mesh.materials.size());
		for (size_t i = 0; i < mesh.materials.size(); ++i) {
			const ObjMaterialDef& src = mesh.materials[i];
			Material dst;
			dst.diffuse = src.diffuse;
			dst.ambient = (Length(src.ambient) > 1e-4f) ? src.ambient : (src.diffuse * 0.45f);
			dst.specular = src.specular;
			dst.specular_exp = std::max(1.0f, src.specular_exp);
			dst.alpha = Clamp(src.alpha, 0.05f, 1.0f);
			if (!src.diffuse_map.empty()) {
				const fs::path tex_path = obj_dir / src.diffuse_map;
				dst.diffuse_texture = scene.LoadTexture(tex_path.string());
			}
			const std::string key = "obj_" + entry.slug + "_" + std::to_string(i) + "_" + src.name;
			entry.mtl_scene_ids.push_back(scene.RegisterMaterial(key, dst));
		}

		// Compute bounds and center horizontally at x=0, z=0 with base resting on y=0
		const Bounds3d raw = ComputeBounds(mesh.triangles);
		const Vec3d center = raw.IsValid() ? raw.Center() : Vec3d(0.0);
		const Vec3d shift(-center.x, raw.IsValid() ? -raw.min.y : 0.0, -center.z);

		entry.mesh_tris.clear();
		entry.mesh_tris.reserve(mesh.triangles.size());
		for (Triangle t : mesh.triangles) {
			for (int k = 0; k < 3; ++k) t.v[k] += shift;
			if (entry.has_mtl && t.material_id >= 0 &&
			    static_cast<size_t>(t.material_id) < entry.mtl_scene_ids.size()) {
				t.material_id = entry.mtl_scene_ids[static_cast<size_t>(t.material_id)];
			} else {
				t.material_id = 0;
			}
			entry.mesh_tris.push_back(t);
		}
		entry.bounds = ComputeBounds(entry.mesh_tris);
		entry.loaded = true;
		DG4_LOG_INFO("VIEWER", "Loaded OBJ '", entry.name, "' (", entry.mesh_tris.size(), " tris, ",
			entry.mtl_scene_ids.size(), " MTL material(s))");
		return true;
	}

	if (entry.kind == AssetKind::BlockCube) {
		const Vec3i tex = scene.LoadTexture(entry.source_path);
		Material mtl;
		mtl.diffuse = Vec3f(1.0f);
		mtl.ambient = Vec3f(0.42f);
		mtl.specular = Vec3f(0.22f);
		mtl.specular_exp = 24.0f;
		mtl.diffuse_texture = tex;
		mtl.alpha = 1.0f;
		entry.block_material_id = scene.RegisterMaterial("viewer_block_" + entry.slug, mtl);

		constexpr double kHalf = 3.0; // matches 6x6x6 world block dimensions
		const std::vector<Triangle> cube = MakeCubeTriangles(Vec3d(kHalf), entry.block_material_id);
		entry.mesh_tris.clear();
		EmitTransformedTriangles(entry.mesh_tris, cube, Translate(Vec3d(0.0, kHalf, 0.0)));
		entry.bounds = ComputeBounds(entry.mesh_tris);
		entry.loaded = true;
		return true;
	}

	entry.loaded = true;
	return true;
}

std::vector<AssetEntry> DiscoverAssets(const std::string& assets_dir, const std::vector<std::string>& cli_objs) {
	namespace fs = std::filesystem;
	std::vector<AssetEntry> entries;

	auto add = [&](AssetEntry e) {
		e.id = static_cast<int>(entries.size()) + 1;
		entries.push_back(std::move(e));
	};

	// 1. User-supplied CLI OBJ files first (if any)
	for (const std::string& p : cli_objs) {
		const fs::path fp(p);
		AssetEntry e;
		e.kind = AssetKind::ObjModel;
		e.source_path = p;
		e.name = fp.stem().string() + " (CLI OBJ)";
		e.slug = MakeSlug(fp.stem().string());
		e.category = "CustomOBJ";
		add(std::move(e));
	}

	// 2. Articulated 3D Pod
	{
		AssetEntry e;
		e.kind = AssetKind::Pod;
		e.name = "Articulated 3D Pod";
		e.slug = "pod";
		e.category = "Vehicle";
		e.source_path = "procedural (Pod + Propeller + 50-Blade Drill + 2x7-Gear Tracks)";
		add(std::move(e));
	}

	// 3. Auto-discovered Wavefront OBJ models under assets/models/
	{
		std::vector<fs::path> obj_paths;
		std::error_code ec;
		const fs::path models_dir = fs::path(assets_dir) / "models";
		if (fs::exists(models_dir, ec)) {
			for (const auto& it : fs::recursive_directory_iterator(models_dir, ec)) {
				if (!it.is_regular_file(ec)) continue;
				if (EqualsIgnoreCase(it.path().extension().string(), ".obj")) {
					obj_paths.push_back(it.path());
				}
			}
		}
		std::sort(obj_paths.begin(), obj_paths.end());
		for (const fs::path& p : obj_paths) {
			AssetEntry e;
			e.kind = AssetKind::ObjModel;
			e.source_path = p.string();
			e.name = p.stem().string();
			e.slug = MakeSlug(p.stem().string());
			e.category = "Model";
			add(std::move(e));
		}
	}

	// 4. All Terrain & Ore Blocks Gallery (4x4 3D Showcase) + Individual Block Cubes
	std::vector<fs::path> block_pngs;
	{
		std::error_code ec;
		const fs::path blocks_dir = fs::path(assets_dir) / "textures" / "blocks";
		if (fs::exists(blocks_dir, ec)) {
			for (const auto& it : fs::directory_iterator(blocks_dir, ec)) {
				if (!it.is_regular_file(ec)) continue;
				if (EqualsIgnoreCase(it.path().extension().string(), ".png")) {
					block_pngs.push_back(it.path());
				}
			}
		}
		std::sort(block_pngs.begin(), block_pngs.end());
	}

	if (!block_pngs.empty()) {
		AssetEntry gal;
		gal.kind = AssetKind::BlockGallery;
		gal.name = "All Terrain & Ore Blocks (" + std::to_string(block_pngs.size()) + "x 3D)";
		gal.slug = "block-gallery";
		gal.category = "Blocks";
		gal.source_path = (fs::path(assets_dir) / "textures" / "blocks").string();
		add(std::move(gal));
	}

	for (const fs::path& p : block_pngs) {
		AssetEntry e;
		e.kind = AssetKind::BlockCube;
		e.source_path = p.string();
		e.name = p.stem().string() + " Block";
		e.slug = "block-" + MakeSlug(p.stem().string());
		e.category = "Block";
		add(std::move(e));
	}

	// 5. Genuine 3D Particles Showcase (Gravel polyhedra + Translucent 3D Fume tetrahedra)
	{
		AssetEntry e;
		e.kind = AssetKind::Particles3D;
		e.name = "3D Gravel & Fume Particles";
		e.slug = "particles-3d";
		e.category = "Particles";
		e.source_path = "procedural (GravelSystem 3D polyhedra + FumeSystem 3D tetrahedra)";
		add(std::move(e));
	}

	return entries;
}

size_t FindAssetIndex(const std::vector<AssetEntry>& entries, const std::string& token) {
	if (token.empty()) return entries.size();
	bool all_digits = true;
	for (unsigned char ch : token) {
		if (!std::isdigit(ch)) { all_digits = false; break; }
	}
	if (all_digits) {
		const int id = std::atoi(token.c_str());
		for (size_t i = 0; i < entries.size(); ++i) {
			if (entries[i].id == id) return i;
		}
	}
	for (size_t i = 0; i < entries.size(); ++i) {
		if (EqualsIgnoreCase(entries[i].slug, token) || EqualsIgnoreCase(entries[i].name, token)) {
			return i;
		}
	}
	return entries.size();
}

void PrintAssetList(const std::vector<AssetEntry>& entries, size_t active_pos = SIZE_MAX) {
	std::cout << "\n3D Assets (" << entries.size() << " total):\n";
	for (size_t i = 0; i < entries.size(); ++i) {
		const AssetEntry& e = entries[i];
		const char* mark = (i == active_pos) ? "->" : "  ";
		std::cout << "  " << mark << "[" << std::setw(2) << e.id << "] "
		          << "(" << std::left << std::setw(9) << e.category << ") "
		          << std::setw(32) << e.name
		          << " [" << std::setw(18) << e.slug << "] "
		          << std::right << e.source_path << "\n";
	}
	std::cout << "\n";
}

void PrintControlsLegend(const std::vector<AssetEntry>& entries) {
	std::cout << "\n=== Digging Game 4 — 3D Ray-Traced Asset Viewer ===\n";
	PrintAssetList(entries);
	std::cout << "Controls:\n"
	          << "  [ / ] or P / N     Previous / Next asset (wraps 1.." << entries.size() << ")\n"
	          << "  PageUp / PageDn    Previous / Next page of 10 assets (or Tab)\n"
	          << "  1..9, 0            Quick-jump to slot 1..10 on current page\n"
	          << "  C                  Print full asset catalog to console\n"
	          << "  ? (or /)           Toggle on-screen help overlay (+ print controls)\n"
	          << "  W/A/S/D or Arrows  Orbit pitch / yaw around asset (or F/H/R/Y)\n"
	          << "  T / G or Q / E     Zoom in / out | Z / X Adjust FoV\n"
	          << "  Space              Toggle auto-turntable rotation\n"
	          << "  F1                 Reset camera to auto-framed view\n"
	          << "  M                  Toggle MTL vs default game material (OBJ models)\n"
	          << "  L                  Cycle lighting preset (Studio / Headlight / Dramatic)\n"
	          << "  F2 / F3 / F4 / F7  Pod propeller / drill fold / tracks / facing (F2 pauses particles)\n"
	          << "  F5 / F6            Toggle studio floor plinth / 3D axes & AABB gizmo\n"
	          << "  Esc                Close help overlay / Quit\n\n";
}

std::string BuildAssetHelpOverlay(const std::vector<AssetEntry>& entries, size_t active_pos,
	const char* light_name, bool use_mtl, bool floor_on, bool gizmo_on) {
	const AssetEntry& e = entries[active_pos];
	const size_t total = entries.size();
	const size_t page = active_pos / kPageSize + 1;
	const size_t total_pages = (total + kPageSize - 1) / kPageSize;

	std::string s;
	s += "# 3D ASSET VIEWER HELP  (#" + std::to_string(e.id) + "/" + std::to_string(total) + " " + e.name + ")\n";
	s += "[ / ] or P / N     Previous / Next asset (wraps 1.." + std::to_string(total) + ")\n";
	s += "PgUp / PgDn / Tab  Previous / Next page (Page " + std::to_string(page) + "/" + std::to_string(total_pages) + ")\n";
	s += "1..9, 0            Quick-jump to slot 1..10 on current page\n";
	s += "C                  Print full asset catalog to console\n";
	s += "---\n";
	s += "W/A/S/D or Arrows  Orbit camera pitch / yaw (or F/H/R/Y)\n";
	s += "T/G or Q/E  Z/X    Zoom in/out  |  Decrease/increase FoV\n";
	s += "Space / F1         Toggle auto-turntable  |  Reset framed view\n";
	s += "---\n";
	s += "L                  Lighting preset [" + std::string(light_name) + "]\n";
	s += "M                  OBJ material mode [" + std::string(use_mtl ? "MTL" : "Default") + "]\n";
	s += "F5 / F6            Studio floor [" + std::string(floor_on ? "ON" : "OFF") + "]  |  3D axes+AABB [" + std::string(gizmo_on ? "ON" : "OFF") + "]\n";
	s += "F2 / F3 / F4 / F7  Pod prop / drill / tracks / flip (F2=particles)\n";
	s += "---\n";
	s += "? (or /)  Esc      Toggle this help  |  Close help / Quit\n";
	s += "* Category: " + e.category + " | Press ? or Esc to close";
	return s;
}

void EmitGalleryTriangles(std::vector<Triangle>& dst, std::vector<AssetEntry>& entries, RenderScene& scene) {
	std::vector<size_t> blocks;
	for (size_t i = 0; i < entries.size(); ++i) {
		if (entries[i].kind == AssetKind::BlockCube) {
			EnsureAssetLoaded(entries[i], scene, entries);
			blocks.push_back(i);
		}
	}
	if (blocks.empty()) return;

	const int cols = static_cast<int>(std::ceil(std::sqrt(static_cast<double>(blocks.size()))));
	const int rows = static_cast<int>((blocks.size() + static_cast<size_t>(cols) - 1) / static_cast<size_t>(cols));
	constexpr double kSpacing = 8.0;
	const double x_offset = -0.5 * (cols - 1) * kSpacing;
	const double z_offset = -0.5 * (rows - 1) * kSpacing;

	for (size_t k = 0; k < blocks.size(); ++k) {
		const int c = static_cast<int>(k) % cols;
		const int r = static_cast<int>(k) / cols;
		const Mat4d xform = Translate(Vec3d(x_offset + c * kSpacing, 0.0, z_offset + r * kSpacing));
		EmitTransformedTriangles(dst, entries[blocks[k]].mesh_tris, xform);
	}
}

void EmitStudioLights(RenderScene& scene, int preset, const Vec3d& target, double radius,
	const Vec3d& cam_pos, bool include_pod_lights, const Pod& pod) {
	const double d = std::max(8.0, radius * 2.6);
	const double p_scale = (d * d) / 900.0; // inverse-square scaling so every asset size is well-lit

	if (preset == 0) { // Studio 3-Point
		scene.AddLight({ target + Vec3d( 0.85 * d,  0.95 * d,  1.05 * d), 3400.0 * p_scale });
		scene.AddLight({ target + Vec3d(-1.05 * d,  0.55 * d,  0.65 * d), 1700.0 * p_scale });
		scene.AddLight({ target + Vec3d( 0.10 * d,  0.80 * d, -1.20 * d), 1500.0 * p_scale });
	} else if (preset == 1) { // Camera Headlight
		scene.AddLight({ cam_pos, 3200.0 * p_scale });
		scene.AddLight({ target + Vec3d(0.0, 1.2 * d, 0.0), 1200.0 * p_scale });
	} else { // Dramatic Single Key
		scene.AddLight({ target + Vec3d(1.15 * d, 1.25 * d, 0.75 * d), 4800.0 * p_scale });
	}

	if (include_pod_lights) {
		// Emit only the Pod's twin spotlights (not its distant world sun lights)
		const Vec3d pos = pod.Body().position;
		const double r = pod.Stats().body_radius;
		scene.AddLight({ pos + Vec3d(r + 0.3, r, -r), 95.0 });
		scene.AddLight({ pos + Vec3d(r + 0.3, r,  r), 95.0 });
	}
}

int RunHeadlessVerify(std::vector<AssetEntry>& entries, const std::vector<size_t>& targets, bool enable_sbvh) {
	RenderScene scene;
	const StudioMaterials studio_mtls = RegisterStudioMaterials(scene);
	Pod pod;
	pod.RegisterMaterials(scene);
	pod.ResetPose(Vec3d(0.0, 2.0, 0.0));
	pod.UpdateShowcase(0.5, true, 1.0, 4.0, false);

	GravelSystem gravels;
	FumeSystem fumes;
	gravels.RegisterMaterials(scene);
	fumes.RegisterMaterials(scene);
	Rng rng(42);
	for (int i = 0; i < 16; ++i) {
		gravels.Spawn(Vec3d(0.0, 1.5, 0.0), Vec3d(rng.Range(-4.0, 4.0), rng.Range(4.0, 10.0), rng.Range(-3.0, 3.0)), rng);
		fumes.Spawn({ Vec3d(0.0, 1.2, 0.0), Vec3d(rng.Range(-1.0, 1.0), 4.0, rng.Range(-1.0, 1.0)), 0.25, 2.2, 0.45, 2.5 }, rng);
	}
	for (int f = 0; f < 40; ++f) {
		gravels.ResetForces();
		gravels.ComputeForces();
		gravels.UpdateVelocity(1.0 / 60.0);
		gravels.UpdatePosition(1.0 / 60.0, XYBounds{ -40.0, 40.0, -40.0, 40.0 });
		fumes.UpdatePosition(1.0 / 60.0);
	}

	BVHBuilder bvh;
	bvh.enable_sbvh = enable_sbvh;
	int failures = 0;

	std::cout << "=== Digging Game 4 — Headless 3D Asset Verification (" << targets.size() << " asset(s)) ===\n";
	for (size_t idx : targets) {
		AssetEntry& e = entries[idx];
		scene.BeginFrame();
		bool ok = EnsureAssetLoaded(e, scene, entries);

		if (ok) {
			if (e.kind == AssetKind::Pod) {
				pod.EmitTriangles(scene.Triangles());
			} else if (e.kind == AssetKind::ObjModel || e.kind == AssetKind::BlockCube) {
				scene.Triangles().insert(scene.Triangles().end(), e.mesh_tris.begin(), e.mesh_tris.end());
			} else if (e.kind == AssetKind::BlockGallery) {
				EmitGalleryTriangles(scene.Triangles(), entries, scene);
			} else if (e.kind == AssetKind::Particles3D) {
				const auto nozzle = MakeCubeTriangles(Vec3d(0.7, 0.5, 0.7), studio_mtls.nozzle);
				EmitTransformedTriangles(scene.Triangles(), nozzle, Translate(Vec3d(0.0, 0.5, 0.0)));
				gravels.EmitTriangles(scene.Triangles());
				fumes.EmitTriangles(scene.Triangles());
			}
		}

		const Bounds3d bounds = ComputeBounds(scene.Triangles());
		bool finite = !scene.Triangles().empty() && bounds.IsValid();
		for (const Triangle& t : scene.Triangles()) {
			for (int k = 0; k < 3; ++k) {
				if (!IsFinite(t.v[k])) { finite = false; break; }
			}
			if (!finite) break;
		}

		int d2 = 0, d4 = 0;
		bool bvh_ok = false;
		if (ok && finite) {
			bvh.Build(scene.Triangles());
			bvh_ok = bvh.VerifyBVH2(scene.Triangles().size(), d2) &&
			         bvh.VerifyBVH4(scene.Triangles().size(), d4);
		}

		const bool pass = ok && finite && bvh_ok;
		if (!pass) ++failures;
		const Vec3d sz = bounds.IsValid() ? bounds.Extent() : Vec3d(0.0);
		std::cout << "  [" << (pass ? "PASS" : "FAIL") << "] #" << e.id
		          << " [" << e.category << "] " << e.name
		          << " (" << e.slug << "): tris=" << scene.Triangles().size()
		          << " bvh4=" << bvh.Nodes4().size() << " depth4=" << d4
		          << " size=(" << std::fixed << std::setprecision(1)
		          << sz.x << "x" << sz.y << "x" << sz.z << ")\n";
	}

	if (failures == 0) {
		std::cout << "ALL " << targets.size() << " 3D ASSETS VERIFIED!\n";
		return 0;
	}
	std::cerr << failures << " ASSET(S) FAILED VERIFICATION!\n";
	return 1;
}

} // namespace
} // namespace dg4

int main(int argc, char** argv) {
	using namespace dg4;

	bool headless = false;
	bool list_only = false;
	bool show_help_cli = false;
	bool enable_sbvh = true;
	bool vsync = true;
	int width = 1100;
	int height = 700;
	std::string cli_assets;
	std::string cli_shaders;
	std::string cli_log;
	std::string asset_token;
	std::vector<std::string> cli_objs;

	for (int i = 1; i < argc; ++i) {
		const std::string arg = argv[i];
		if (arg == "--headless") {
			headless = true;
		} else if (arg == "--list") {
			list_only = true;
		} else if (arg == "--help" || arg == "-h") {
			show_help_cli = true;
		} else if (arg == "--no-sbvh") {
			enable_sbvh = false;
		} else if (arg == "--no-vsync") {
			vsync = false;
		} else if (arg == "--width" && i + 1 < argc) {
			width = std::atoi(argv[++i]);
		} else if (arg == "--height" && i + 1 < argc) {
			height = std::atoi(argv[++i]);
		} else if (arg == "--assets" && i + 1 < argc) {
			cli_assets = argv[++i];
		} else if (arg == "--shaders" && i + 1 < argc) {
			cli_shaders = argv[++i];
		} else if (arg == "--log" && i + 1 < argc) {
			cli_log = argv[++i];
		} else if (arg == "--asset" && i + 1 < argc) {
			asset_token = argv[++i];
		} else if (arg == "--obj" && i + 1 < argc) {
			cli_objs.push_back(argv[++i]);
		} else if (!arg.empty() && arg[0] != '-') {
			cli_objs.push_back(arg);
		}
	}

	const ResolvedPaths paths = ResolveProjectPaths(
		(argc > 0) ? argv[0] : nullptr, cli_assets, cli_shaders, cli_log);
	std::vector<AssetEntry> entries = DiscoverAssets(paths.assets_dir, cli_objs);

	if (entries.empty()) {
		std::cerr << "No 3D assets found under '" << paths.assets_dir << "'.\n";
		return 1;
	}

	if (list_only) {
		PrintAssetList(entries);
		return 0;
	}
	if (show_help_cli) {
		PrintControlsLegend(entries);
		std::cout << "CLI Options:\n"
		          << "  --list                List all discovered 3D assets (IDs, slugs, paths)\n"
		          << "  --asset <id|slug>     Start at (or verify headless) a specific asset\n"
		          << "  --obj <path.obj>      Load an arbitrary Wavefront OBJ file directly\n"
		          << "  --headless            Verify asset loading + BVH4 build without GUI\n"
		          << "  --width N --height N --no-vsync --no-sbvh\n";
		return 0;
	}

	size_t start_pos = 0;
	std::vector<size_t> targets;
	if (!asset_token.empty()) {
		const size_t found = FindAssetIndex(entries, asset_token);
		if (found >= entries.size()) {
			std::cerr << "Unknown asset '" << asset_token << "'. Use --list to inspect available assets.\n";
			return 1;
		}
		start_pos = found;
		targets.push_back(found);
	} else {
		for (size_t i = 0; i < entries.size(); ++i) targets.push_back(i);
	}

	if (headless) {
		return RunHeadlessVerify(entries, targets, enable_sbvh);
	}

	const std::string log_path = cli_log.empty()
		? (std::filesystem::path(paths.root_dir) / "asset_viewer.log").string()
		: cli_log;
	log::Init(log_path);
	log::InstallCrashHandlers();
	DG4_LOG_INFO("BOOT", "Digging Game 4 — 3D Asset Viewer starting (assets='", paths.assets_dir,
		"', shaders='", paths.shaders_dir, "', discovered=", entries.size(), ")");

	PrintControlsLegend(entries);

	try {
		PlatformWindow window;
		WindowConfig win_cfg;
		win_cfg.title = "Digging Game 4 — 3D Asset Viewer | ?=Help";
		win_cfg.width = width;
		win_cfg.height = height;
		win_cfg.resizable = true;
		win_cfg.vsync = vsync;

		std::string err;
		if (!window.Create(win_cfg, &err)) {
			DG4_LOG_FATAL("VIEWER", "Window creation failed: ", err);
			log::Shutdown();
			return 1;
		}
		if (!gl::LoadGL43(&err)) {
			DG4_LOG_FATAL("VIEWER", "OpenGL 4.3 loader failed: ", err);
			log::Shutdown();
			return 1;
		}
		gl::EnableDebugLogging();
		gl::PrintDeviceInfo();

		RaytracerRenderer renderer;
		if (!renderer.Init(window.Width(), window.Height(), paths.shaders_dir, &err)) {
			DG4_LOG_FATAL("VIEWER", "Renderer init failed: ", err);
			log::Shutdown();
			return 1;
		}
		renderer.Bvh().enable_sbvh = enable_sbvh;

		RenderScene scene;
		const StudioMaterials studio_mtls = RegisterStudioMaterials(scene);

		// Live Pod showcase instance
		Pod pod;
		pod.RegisterMaterials(scene);
		pod.ResetPose(Vec3d(0.0, 2.0, 0.0));

		// Live genuine 3D particle showcase
		GravelSystem gravels;
		FumeSystem fumes;
		gravels.RegisterMaterials(scene);
		fumes.RegisterMaterials(scene);
		Rng rng(2026);
		double particle_emit_accum = 0.0;
		bool particles_paused = false;

		// Viewer state
		size_t active_pos = start_pos;
		bool auto_turntable = true;
		bool use_mtl = true;
		bool show_floor = true;
		bool show_gizmo = false;
		bool show_help = false;
		int light_preset = 0; // 0=Studio, 1=Headlight, 2=Dramatic
		static constexpr const char* kLightNames[3] = { "Studio", "Headlight", "Dramatic" };

		// Pod articulation state
		bool pod_spin_prop = true;
		int pod_drill_mode = 1; // 0=Retracted(0), 1=Forward(+1), 2=Down(-1)
		static constexpr double kDrillTargets[3] = { 0.0, 1.0, -1.0 };
		int pod_track_mode = 1; // 0=Stop(0), 1=Forward(+4), 2=Reverse(-4)
		static constexpr double kTrackSpeeds[3] = { 0.0, 4.0, -4.0 };
		bool pod_facing_left = false;

		// Auto-framed orbit camera
		double orbit_yaw = 0.55;
		double orbit_pitch = 0.30;
		double orbit_dist = 14.0;
		double cam_fov = 52.0 * constants::kDegToRad;
		Vec3d cam_target(0.0, 2.0, 0.0);
		double asset_radius = 4.0;
		Bounds3d asset_bounds;

		auto refresh_help_if_open = [&]() {
			if (show_help) {
				renderer.SetOverlayText(BuildAssetHelpOverlay(
					entries, active_pos, kLightNames[light_preset], use_mtl, show_floor, show_gizmo));
			}
		};

		auto frame_current_asset = [&]() {
			AssetEntry& e = entries[active_pos];
			EnsureAssetLoaded(e, scene, entries);

			if (e.kind == AssetKind::Pod) {
				asset_bounds = Bounds3d{ Vec3d(-3.2, 0.0, -2.5), Vec3d(3.2, 5.5, 2.5) };
			} else if (e.kind == AssetKind::BlockGallery) {
				std::vector<Triangle> tmp;
				EmitGalleryTriangles(tmp, entries, scene);
				asset_bounds = ComputeBounds(tmp);
			} else if (e.kind == AssetKind::Particles3D) {
				asset_bounds = Bounds3d{ Vec3d(-4.5, 0.0, -4.5), Vec3d(4.5, 8.5, 4.5) };
			} else {
				asset_bounds = e.bounds.IsValid() ? e.bounds : Bounds3d{ Vec3d(-3.0, 0.0, -3.0), Vec3d(3.0, 6.0, 3.0) };
			}

			cam_target = asset_bounds.Center();
			asset_radius = std::max(2.0, Length(asset_bounds.Extent()) * 0.5);
			orbit_dist = std::max(5.0, asset_radius * 2.55);
			orbit_yaw = 0.55;
			orbit_pitch = 0.30;
			cam_fov = 52.0 * constants::kDegToRad;

			DG4_LOG_INFO("VIEWER", "Selected #", e.id, "/", entries.size(),
				" [", e.category, "] '", e.name, "' (radius=", asset_radius, ")");
			refresh_help_if_open();
		};

		frame_current_asset();

		using Clock = std::chrono::steady_clock;
		auto last_time = Clock::now();
		auto last_report = last_time;
		int frame_count = 0;

		while (!window.ShouldClose()) {
			window.PollEvents();
			const InputState& in = window.Input();

			if (in.WasPressed(Key::Slash)) {
				show_help = !show_help;
				if (show_help) {
					renderer.SetOverlayText(BuildAssetHelpOverlay(
						entries, active_pos, kLightNames[light_preset], use_mtl, show_floor, show_gizmo));
					PrintControlsLegend(entries);
				} else {
					renderer.SetOverlayText("");
				}
			}
			if (in.WasPressed(Key::Escape)) {
				if (show_help) {
					show_help = false;
					renderer.SetOverlayText("");
				} else {
					window.RequestClose();
					break;
				}
			}
			if (window.ConsumeResized()) {
				renderer.Resize(window.Width(), window.Height());
			}

			const size_t total = entries.size();
			if (in.WasPressed(Key::LeftBracket) || in.WasPressed(Key::P)) {
				active_pos = (active_pos + total - 1) % total;
				frame_current_asset();
			}
			if (in.WasPressed(Key::RightBracket) || in.WasPressed(Key::N)) {
				active_pos = (active_pos + 1) % total;
				frame_current_asset();
			}
			const size_t total_pages = (total + kPageSize - 1) / kPageSize;
			if (total_pages > 1) {
				const size_t cur_page = active_pos / kPageSize;
				if (in.WasPressed(Key::PageDown) || in.WasPressed(Key::Tab)) {
					active_pos = ((cur_page + 1) % total_pages) * kPageSize;
					frame_current_asset();
				}
				if (in.WasPressed(Key::PageUp)) {
					active_pos = ((cur_page + total_pages - 1) % total_pages) * kPageSize;
					frame_current_asset();
				}
			}
			const Key digit_keys[10] = {
				Key::Digit1, Key::Digit2, Key::Digit3, Key::Digit4, Key::Digit5,
				Key::Digit6, Key::Digit7, Key::Digit8, Key::Digit9, Key::Digit0
			};
			const size_t page_base = (active_pos / kPageSize) * kPageSize;
			for (size_t slot = 0; slot < 10; ++slot) {
				if (in.WasPressed(digit_keys[slot])) {
					const size_t target = page_base + slot;
					if (target < total) {
						active_pos = target;
						frame_current_asset();
					}
				}
			}

			if (in.WasPressed(Key::C)) PrintAssetList(entries, active_pos);
			if (in.WasPressed(Key::Space)) {
				auto_turntable = !auto_turntable;
				DG4_LOG_INFO("VIEWER", "Turntable = ", auto_turntable ? "ON" : "OFF");
			}
			if (in.WasPressed(Key::M)) {
				use_mtl = !use_mtl;
				DG4_LOG_INFO("VIEWER", "OBJ material mode = ", use_mtl ? "MTL" : "Default");
				refresh_help_if_open();
			}
			if (in.WasPressed(Key::L)) {
				light_preset = (light_preset + 1) % 3;
				DG4_LOG_INFO("VIEWER", "Lighting preset = ", kLightNames[light_preset]);
				refresh_help_if_open();
			}
			if (in.WasPressed(Key::F1)) frame_current_asset();
			if (in.WasPressed(Key::F2)) {
				if (entries[active_pos].kind == AssetKind::Particles3D) {
					particles_paused = !particles_paused;
					DG4_LOG_INFO("VIEWER", "Particles = ", particles_paused ? "PAUSED" : "RUNNING");
				} else {
					pod_spin_prop = !pod_spin_prop;
					DG4_LOG_INFO("VIEWER", "Pod propeller = ", pod_spin_prop ? "SPINNING" : "FOLDED");
				}
			}
			if (in.WasPressed(Key::F3)) {
				pod_drill_mode = (pod_drill_mode + 1) % 3;
				DG4_LOG_INFO("VIEWER", "Pod drill fold target = ", kDrillTargets[pod_drill_mode]);
			}
			if (in.WasPressed(Key::F4)) {
				pod_track_mode = (pod_track_mode + 1) % 3;
				DG4_LOG_INFO("VIEWER", "Pod track speed = ", kTrackSpeeds[pod_track_mode]);
			}
			if (in.WasPressed(Key::F5)) {
				show_floor = !show_floor;
				DG4_LOG_INFO("VIEWER", "Studio floor = ", show_floor ? "ON" : "OFF");
				refresh_help_if_open();
			}
			if (in.WasPressed(Key::F6)) {
				show_gizmo = !show_gizmo;
				DG4_LOG_INFO("VIEWER", "3D axes & AABB gizmo = ", show_gizmo ? "ON" : "OFF");
				refresh_help_if_open();
			}
			if (in.WasPressed(Key::F7)) {
				pod_facing_left = !pod_facing_left;
				DG4_LOG_INFO("VIEWER", "Pod facing = ", pod_facing_left ? "LEFT (180 deg)" : "RIGHT (0 deg)");
			}

			const auto now = Clock::now();
			const double dt = std::min(std::chrono::duration<double>(now - last_time).count(), 0.05);
			last_time = now;

			// Orbit camera controls
			const bool yaw_l = in.IsDown(Key::A) || in.IsDown(Key::Left) || in.IsDown(Key::F);
			const bool yaw_r = in.IsDown(Key::D) || in.IsDown(Key::Right) || in.IsDown(Key::H);
			const bool pit_u = in.IsDown(Key::W) || in.IsDown(Key::Up) || in.IsDown(Key::R);
			const bool pit_d = in.IsDown(Key::S) || in.IsDown(Key::Down) || in.IsDown(Key::Y);
			const bool zoom_in  = in.IsDown(Key::T) || in.IsDown(Key::Q);
			const bool zoom_out = in.IsDown(Key::G) || in.IsDown(Key::E);

			if (yaw_l) orbit_yaw -= 1.6 * dt;
			if (yaw_r) orbit_yaw += 1.6 * dt;
			if (auto_turntable && !yaw_l && !yaw_r) orbit_yaw += 0.45 * dt;
			if (pit_u) orbit_pitch = Clamp(orbit_pitch + 1.3 * dt, -1.48, 1.48);
			if (pit_d) orbit_pitch = Clamp(orbit_pitch - 1.3 * dt, -1.48, 1.48);
			if (zoom_in)  orbit_dist = Clamp(orbit_dist * std::exp(-1.2 * dt), asset_radius * 0.7, asset_radius * 12.0);
			if (zoom_out) orbit_dist = Clamp(orbit_dist * std::exp( 1.2 * dt), asset_radius * 0.7, asset_radius * 12.0);
			if (in.IsDown(Key::Z)) cam_fov = Clamp(cam_fov - 0.6 * dt, 0.35, 1.85);
			if (in.IsDown(Key::X)) cam_fov = Clamp(cam_fov + 0.6 * dt, 0.35, 1.85);

			// Update live animated assets
			AssetEntry& active = entries[active_pos];
			if (active.kind == AssetKind::Pod) {
				pod.UpdateShowcase(dt, pod_spin_prop, kDrillTargets[pod_drill_mode],
					kTrackSpeeds[pod_track_mode], pod_facing_left);
			} else if (active.kind == AssetKind::Particles3D && !particles_paused) {
				particle_emit_accum += dt;
				while (particle_emit_accum >= 0.045) {
					particle_emit_accum -= 0.045;
					gravels.Spawn(Vec3d(0.0, 1.1, 0.0),
						Vec3d(rng.Range(-3.5, 3.5), rng.Range(6.5, 11.5), rng.Range(-3.5, 3.5)), rng);
					fumes.Spawn({
						Vec3d(0.0, 1.2, 0.0),
						Vec3d(rng.Range(-0.8, 0.8), rng.Range(3.0, 4.8), rng.Range(-0.8, 0.8)),
						0.25, 2.4, 0.55, 2.6
					}, rng);
				}
				gravels.ResetForces();
				gravels.ComputeForces();
				gravels.UpdateVelocity(dt);
				gravels.UpdatePosition(dt, XYBounds{ -20.0, 20.0, 0.0, 25.0 });
				fumes.UpdatePosition(dt);
			}

			// Assemble 3D ray-traced studio scene
			scene.BeginFrame();
			const Vec3d cam_offset(
				orbit_dist * std::cos(orbit_pitch) * std::sin(orbit_yaw),
				orbit_dist * std::sin(orbit_pitch),
				orbit_dist * std::cos(orbit_pitch) * std::cos(orbit_yaw));
			scene.Camera().position = cam_target + cam_offset;
			scene.Camera().direction = SafeNormalize(cam_target - scene.Camera().position, Vec3d(0.0, 0.0, -1.0));
			scene.Camera().up = Vec3d(0.0, 1.0, 0.0);
			scene.Camera().fov = cam_fov;

			EmitStudioLights(scene, light_preset, cam_target, asset_radius,
				scene.Camera().position, active.kind == AssetKind::Pod, pod);

			if (show_floor) {
				EmitStudioFloor(scene.Triangles(), asset_radius, studio_mtls);
			}

			if (active.kind == AssetKind::Pod) {
				pod.EmitTriangles(scene.Triangles());
			} else if (active.kind == AssetKind::ObjModel) {
				if (use_mtl || !active.has_mtl) {
					scene.Triangles().insert(scene.Triangles().end(), active.mesh_tris.begin(), active.mesh_tris.end());
				} else {
					for (Triangle t : active.mesh_tris) {
						t.material_id = 0;
						scene.Triangles().push_back(t);
					}
				}
			} else if (active.kind == AssetKind::BlockGallery) {
				EmitGalleryTriangles(scene.Triangles(), entries, scene);
			} else if (active.kind == AssetKind::BlockCube) {
				scene.Triangles().insert(scene.Triangles().end(), active.mesh_tris.begin(), active.mesh_tris.end());
			} else if (active.kind == AssetKind::Particles3D) {
				const auto nozzle = MakeCubeTriangles(Vec3d(0.7, 0.5, 0.7), studio_mtls.nozzle);
				EmitTransformedTriangles(scene.Triangles(), nozzle, Translate(Vec3d(0.0, 0.5, 0.0)));
				gravels.EmitTriangles(scene.Triangles());
				fumes.EmitTriangles(scene.Triangles());
			}

			if (show_gizmo) {
				EmitGizmo3D(scene.Triangles(), asset_bounds, asset_radius, studio_mtls);
			}

			const RenderStats rstats = renderer.Render(scene, rng.NextU32());
			window.SwapBuffers();

			++frame_count;
			const double report_dt = std::chrono::duration<double>(now - last_report).count();
			if (report_dt >= 0.5) {
				char title[256];
				std::snprintf(title, sizeof(title),
					"[#%d/%zu %s: %s] %.1f FPS | %d tris | %d BVH4 | Light:%s %s | ?=Help",
					active.id, total, active.category.c_str(), active.name.c_str(),
					frame_count / report_dt, rstats.triangle_count, rstats.bvh4_node_count,
					kLightNames[light_preset], auto_turntable ? "SPIN" : "HOLD");
				window.SetTitle(title);
				frame_count = 0;
				last_report = now;
			}
		}

		renderer.Shutdown();
		window.Destroy();
	} catch (const std::exception& e) {
		DG4_LOG_FATAL("CRASH", "Unhandled exception in asset_viewer: ", e.what());
		log::Shutdown();
		return 1;
	}

	log::Shutdown();
	return 0;
}
