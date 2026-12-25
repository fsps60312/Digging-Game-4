#include "apps/asset_viewer/asset_catalog.hpp"
#include "apps/asset_viewer/verification_scenarios.hpp"

#include "assets/obj_loader.hpp"
#include "core/log.hpp"
#include "core/version.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <iomanip>
#include <iostream>

namespace dg4 {
namespace viewer {

namespace {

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

} // namespace

Bounds3d ComputeBounds(const std::vector<Triangle>& tris) {
	Bounds3d b;
	for (const Triangle& t : tris) {
		b.Expand(t.v[0]);
		b.Expand(t.v[1]);
		b.Expand(t.v[2]);
	}
	return b;
}

bool EnsureAssetLoaded(AssetEntry& entry, RenderScene& scene) {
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
			const bool white_ka = (src.ambient.x >= 0.99f && src.ambient.y >= 0.99f && src.ambient.z >= 0.99f);
			dst.ambient = (!white_ka && Length(src.ambient) > 1e-4f) ? src.ambient : (src.diffuse * 0.40f);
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

		constexpr double kHalf = 3.0;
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

	{
		AssetEntry e;
		e.kind = AssetKind::Pod;
		e.name = "Articulated 3D Pod";
		e.slug = "pod";
		e.category = "Vehicle";
		e.source_path = "procedural (Pod + Propeller + 50-Blade Drill + 2x7-Gear Tracks)";
		add(std::move(e));
	}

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

	{
		AssetEntry e;
		e.kind = AssetKind::Particles3D;
		e.name = "3D Gravel & Fume Particles";
		e.slug = "particles-3d";
		e.category = "Particles";
		e.source_path = "procedural (GravelSystem 3D polyhedra + FumeSystem 3D tetrahedra)";
		add(std::move(e));
	}

	const auto& scenarios = GetVerificationScenarios();
	for (size_t i = 0; i < scenarios.size(); ++i) {
		const WorldScenarioPreset& p = scenarios[i];
		AssetEntry e;
		e.kind = AssetKind::WorldScenario;
		e.name = p.name;
		e.slug = p.slug;
		e.category = "Scenario";
		e.source_path = std::string(p.group) + " — " + p.description;
		e.scenario_index = static_cast<int>(i);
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

void EmitGalleryTriangles(std::vector<Triangle>& dst, std::vector<AssetEntry>& entries, RenderScene& scene) {
	std::vector<size_t> blocks;
	for (size_t i = 0; i < entries.size(); ++i) {
		if (entries[i].kind == AssetKind::BlockCube) {
			EnsureAssetLoaded(entries[i], scene);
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

void PrintAssetList(const std::vector<AssetEntry>& entries, size_t active_pos) {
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
	std::cout << "\n=== Digging Game 4 v" << EngineVersionString() << " — 3D Ray-Traced Asset Viewer ===\n";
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
	          << "  F8                 Cycle Pod livery (Deep-Earth Rig / Cobalt Vanguard / Crimson Rescue)\n"
	          << "  F5 / F6            Toggle studio floor plinth / 3D axes & AABB gizmo\n"
	          << "  F12                Save ray-traced PNG screenshot (<slug>_snapshot.png)\n"
	          << "  Esc                Close help overlay / Quit\n"
	          << "World Scenario Controls (entries with category 'Scenario'):\n"
	          << "  W/A/S/D or Arrows  Look pitch / yaw | T/G or Q/E Fwd/Back | F/H Strafe | R/Y Alt (Shift=3x)\n"
	          << "  Space              Toggle live day cycle & smoke/sun/event animation\n"
	          << "  F2 / F3 / F4       Cycle Cute Sun expr / Trigger pod-react / Cycle sky spectacle\n"
	          << "  F5 / F6 (hold)     Scrub time of day backward / forward\n"
	          << "  F7 / Shift+F7      Refresh terrain with random seed / Reset to default seed\n\n";
}

std::string BuildAssetHelpOverlay(const std::vector<AssetEntry>& entries, size_t active_pos,
	const char* light_name, bool use_mtl, bool floor_on, bool gizmo_on) {
	const AssetEntry& e = entries[active_pos];
	const size_t total = entries.size();
	const size_t page = active_pos / kPageSize + 1;
	const size_t total_pages = (total + kPageSize - 1) / kPageSize;

	std::string s;
	s += "# 3D ASSET VIEWER v" + std::string(EngineVersionString()) + " HELP  (#" + std::to_string(e.id) + "/" + std::to_string(total) + " " + e.name + ")\n";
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
	s += "F8                 Cycle Pod livery (Amber / Cobalt / Crimson)\n";
	s += "F12                Save PNG screenshot (<slug>_snapshot.png)\n";
	s += "---\n";
	s += "? (or /)  Esc      Toggle this help  |  Close help / Quit\n";
	s += "* Category: " + e.category + " | Press ? or Esc to close";
	return s;
}

std::string BuildScenarioHelpOverlay(const std::vector<AssetEntry>& entries, size_t active_pos,
	const std::string& time_str, bool live_play, const char* sun_expr_name, const char* event_name,
	bool supports_seed, const std::string& seed_str) {
	const AssetEntry& e = entries[active_pos];
	const size_t total = entries.size();
	const size_t page = active_pos / kPageSize + 1;
	const size_t total_pages = (total + kPageSize - 1) / kPageSize;

	std::string s;
	s += "# SCENARIO VIEWER v" + std::string(EngineVersionString()) + " HELP  (#" + std::to_string(e.id) + "/" + std::to_string(total) + " " + e.name + ")\n";
	s += "[ / ] or P / N     Previous / Next entry (wraps 1.." + std::to_string(total) + ")\n";
	s += "PgUp / PgDn / Tab  Previous / Next page (Page " + std::to_string(page) + "/" + std::to_string(total_pages) + ")\n";
	s += "1..9, 0  /  C      Slot jump  |  Print full catalog to console\n";
	s += "---\n";
	s += "W/A/S/D or Arrows  Look pitch / yaw\n";
	s += "T/G or Q/E  F/H    Move fwd/back  |  Strafe left/right  (Shift=3x)\n";
	s += "R / Y    Z / X     Altitude up/down  |  Telephoto / wide FoV\n";
	s += "---\n";
	s += "Space / F1         Live day cycle [" + std::string(live_play ? "PLAY" : "HOLD") + "]  |  Reset preset\n";
	s += "F2 / F3            Cute Sun expr [" + std::string(sun_expr_name) + "]  |  Trigger pod react\n";
	s += "F4                 Cycle sky spectacle [" + std::string(event_name) + "]\n";
	s += "F5 / F6 (hold)     Scrub time [" + time_str + "] backward / forward\n";
	if (supports_seed) {
		s += "F7 / Shift+F7      New terrain seed [" + seed_str + "]  |  Reset\n";
	} else {
		s += "F7 / Shift+F7      Terrain seed [n/a for this scenario]\n";
	}
	s += "F8 / F12           Cycle Pod livery  |  Save PNG snapshot\n";
	s += "---\n";
	s += "? (or /)  Esc      Toggle this help  |  Close help / Quit\n";
	s += "* " + e.source_path;
	return s;
}

} // namespace viewer
} // namespace dg4
