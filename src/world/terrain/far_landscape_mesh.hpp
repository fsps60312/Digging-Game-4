#pragma once

#include "assets/mesh_primitives.hpp"
#include "core/math.hpp"
#include "render/render_scene.hpp"
#include "world/terrain/world_grid.hpp"

#include <cstdint>
#include <vector>

namespace dg4 {

// Builds genuine 3D triangle meshes (with baked procedural biome & tiled soil-wall textures)
// for the rear meadow shelf, continuous 3D background terrain (shoreline-clipped against the
// 6,371 km curved ocean cylinder), and recessed soil back wall behind underground caves.
// Traced by the standard BVH4 ray tracer — zero terrain raymarching or analytic ground/wall
// special cases needed in any GPU/CPU shader.
class FarLandscapeMesh {
public:
	void Init(RenderScene& scene, float surface_y, float slab_back_z, float ground_far_z,
		float seed, const Vec3i& soil_tex);

	// Emits frustum-culled terrain chunks + visible underground soil back-wall quads.
	void EmitVisible(std::vector<Triangle>& out, const XYBounds& visible, const CameraState& cam) const;

	bool IsInitialized() const { return initialized_; }
	const std::vector<Triangle>& ChunkTriangles(size_t i) const { return chunks_[i].tris; }
	size_t ChunkCount() const { return chunks_.size(); }
	size_t TotalTerrainTriangleCount() const;
	float SurfaceY() const { return surface_y_; }
	float SlabBackZ() const { return slab_back_z_; }

private:
	struct TerrainChunk {
		float x_min = 0.0f;
		float x_max = 0.0f;
		std::vector<Triangle> tris;
	};

	bool initialized_ = false;
	float surface_y_ = -24.0f;
	float slab_back_z_ = -2.5f;
	float ground_far_z_ = -36.0f;
	int32_t terrain_mtl_id_ = 0;
	int32_t soil_wall_mtl_id_ = 0;
	std::vector<TerrainChunk> chunks_;
};

} // namespace dg4
