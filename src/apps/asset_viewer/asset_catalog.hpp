#pragma once

#include "assets/mesh_primitives.hpp"
#include "core/math.hpp"
#include "render/render_scene.hpp"

#include <cfloat>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace dg4 {
namespace viewer {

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
	Particles3D,
	WorldScenario
};

struct AssetEntry {
	int id = 0;
	std::string slug;
	std::string name;
	std::string category;
	std::string source_path;
	AssetKind kind = AssetKind::ObjModel;

	bool loaded = false;
	std::vector<Triangle> mesh_tris;
	std::vector<int32_t> mtl_scene_ids;
	bool has_mtl = false;
	Bounds3d bounds;

	int32_t block_material_id = -1;
	int scenario_index = -1;
};

Bounds3d ComputeBounds(const std::vector<Triangle>& tris);
std::vector<AssetEntry> DiscoverAssets(const std::string& assets_dir, const std::vector<std::string>& cli_objs);
size_t FindAssetIndex(const std::vector<AssetEntry>& entries, const std::string& token);
bool EnsureAssetLoaded(AssetEntry& entry, RenderScene& scene);
void EmitGalleryTriangles(std::vector<Triangle>& dst, std::vector<AssetEntry>& entries, RenderScene& scene);

void PrintAssetList(const std::vector<AssetEntry>& entries, size_t active_pos = SIZE_MAX);
void PrintControlsLegend(const std::vector<AssetEntry>& entries);
std::string BuildAssetHelpOverlay(const std::vector<AssetEntry>& entries, size_t active_pos,
	const char* light_name, bool use_mtl, bool floor_on, bool gizmo_on);
std::string BuildScenarioHelpOverlay(const std::vector<AssetEntry>& entries, size_t active_pos,
	const std::string& time_str, bool live_play, const char* sun_expr_name, const char* event_name,
	bool supports_seed, const std::string& seed_str);

} // namespace viewer
} // namespace dg4
