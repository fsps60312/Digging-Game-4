#pragma once

#include "assets/mesh_primitives.hpp"
#include "core/math.hpp"
#include "render/render_scene.hpp"
#include "world/terrain/world_grid.hpp"

#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>

namespace dg4 {

// Builds genuine 3D triangle meshes (with baked procedural biome & tiled soil-wall textures)
// for the rear meadow shelf, native arbitrary-X non-repeating background terrain (shoreline-clipped
// against the 6,371 km curved ocean cylinder), and recessed soil back wall behind underground caves.
//
// Streams 230 m wide terrain chunks on demand through a bounded 16-slot LRU pool with reusable
// in-place procedural texture slots so GPU texture memory stays strictly constant at any world X.
class FarLandscapeMesh {
public:
	static constexpr double kChunkWidth = 230.0;
	static constexpr size_t kMaxChunkSlots = 18;

	void Init(RenderScene& scene, float surface_y, float slab_back_z, float ground_far_z,
		uint64_t terrain_seed, const Vec3i& soil_tex);

	// Changes the terrain seed and invalidates cached chunks so the next EmitVisible rebuilds in-place.
	void SetSeed(uint64_t terrain_seed);

	// Streams visible terrain chunks into the LRU pool and emits them + visible underground soil back wall.
	void EmitVisible(RenderScene& scene, std::vector<Triangle>& out, const XYBounds& visible, const CameraState& cam);

	bool IsInitialized() const { return initialized_; }
	const std::vector<Triangle>& ChunkTriangles(size_t i) const { return slots_[i].tris; }
	size_t ChunkCount() const { return slots_.size(); }
	size_t OccupiedChunkCount() const { return chunk_to_slot_.size(); }
	size_t TotalTerrainTriangleCount() const;
	uint64_t TerrainSeed() const { return terrain_seed_; }
	float SurfaceY() const { return surface_y_; }
	float SlabBackZ() const { return slab_back_z_; }

private:
	struct ChunkSlot {
		bool occupied = false;
		int64_t chunk_ix = 0;
		uint64_t last_used_frame = 0;
		std::string tex_name;
		int32_t material_id = 0;
		std::vector<Triangle> tris;
	};

	// Pure thread-safe bake of one chunk's biome texture and shoreline-clipped mesh.
	void BakeChunkData(int64_t chunk_ix, int32_t material_id,
		std::vector<Vec4f>& out_px, std::vector<Triangle>& out_tris) const;

	std::vector<size_t> EnsureChunksBatch(RenderScene& scene, const std::vector<int64_t>& chunk_indices);

	bool initialized_ = false;
	float surface_y_ = -24.0f;
	float slab_back_z_ = -2.5f;
	float ground_far_z_ = -36.0f;
	uint64_t terrain_seed_ = 0x20261223CAFEBABEULL;
	uint64_t frame_counter_ = 0;
	int32_t soil_wall_mtl_id_ = 0;
	std::vector<ChunkSlot> slots_;
	std::unordered_map<int64_t, size_t> chunk_to_slot_;
};

} // namespace dg4
