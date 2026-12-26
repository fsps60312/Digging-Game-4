#pragma once

#include "assets/mesh_primitives.hpp"
#include "core/constants.hpp"
#include "core/events.hpp"
#include "core/math.hpp"
#include "physics/collision_world.hpp"
#include "render/render_scene.hpp"
#include "world/terrain/block_types.hpp"

#include <array>
#include <cstdint>
#include <functional>
#include <string>
#include <unordered_map>
#include <vector>

namespace dg4 {

struct XYBounds {
	double x_min = -40.0;
	double x_max = 40.0;
	double y_min = -40.0;
	double y_max = 40.0;
};

struct BlockCell {
	uint16_t type = 0; // 0 = empty
	DigDirection dig_dir = DigDirection::Down;
	double dig_progress = 0.0;

	bool IsSolid() const { return type != 0; }
};

struct ChunkCoord {
	int32_t cx = 0;
	int32_t cy = 0;

	bool operator==(const ChunkCoord& o) const { return cx == o.cx && cy == o.cy; }
};

struct ChunkCoordHash {
	size_t operator()(const ChunkCoord& c) const noexcept {
		const uint64_t h = (static_cast<uint64_t>(static_cast<uint32_t>(c.cx)) << 32u) |
		                   static_cast<uint32_t>(c.cy);
		return std::hash<uint64_t>{}(h);
	}
};

// Chunked 2D terrain grid (16x16 value-type cells, lazy generation, dirty-cached 3D meshes).
class WorldGrid final : public ICollisionWorld {
public:
	static constexpr int kChunkSize = 16;
	using GeneratorFn = std::function<uint16_t(int32_t gx, int32_t gy)>;

	explicit WorldGrid(const Vec3d& anchor = Vec3d(0.0, 0.0, -constants::kBlockDepth * 0.5));

	void RegisterDefaultBlocks(RenderScene* scene, const std::string& texture_dir = "assets/textures/blocks");
	void SetDefaultDiggingGame2Generator(uint64_t seed);
	void SetGenerator(GeneratorFn gen);
	void Clear();

	const BlockDef& GetBlockDef(uint16_t block_type) const;
	size_t BlockDefCount() const { return block_defs_.size(); }

	// Direct cell access
	void SetBlock(const Vec2i& cell, uint16_t block_type);
	const BlockCell* GetCell(const Vec2i& cell) const;

	// ICollisionWorld
	bool IsCollidable(const Vec3d& world_pos) const override;
	Vec2i WorldToCell(const Vec3d& world_pos) const override;
	Vec3d CellCenter(const Vec2i& cell) const override;
	bool HasBlock(const Vec2i& cell) const override;
	bool IsDrillable(const Vec2i& cell) const override;
	bool GetBlockSolidBounds(const Vec2i& cell, Vec2d& out_min, Vec2d& out_max) const override;
	void CollectStaticObstacles(const Vec2d& query_min, const Vec2d& query_max,
		std::vector<StaticBox2D>& out_boxes) const override;
	void ClearStaticObstacles() { static_obstacles_.clear(); }
	void AddStaticObstacle(const Vec2d& min_pt, const Vec2d& max_pt) {
		static_obstacles_.push_back(StaticBox2D{ min_pt, max_pt });
	}
	bool SetBlockDigState(const Vec2i& cell, DigDirection dir, double progress) override;
	double GetBlockDigProgress(const Vec2i& cell) const override;
	DigDirection GetBlockDigDirection(const Vec2i& cell) const override;
	bool DestroyBlock(const Vec2i& cell, uint16_t* out_destroyed_type = nullptr) override;

	// Emits all solid block 3D triangles within `bounds` into `dst` (using per-chunk cached meshes).
	void EmitVisibleTriangles(std::vector<Triangle>& dst, const XYBounds& bounds);

	static XYBounds ComputeVisibleXYBounds(const CameraState& camera, int viewport_w, int viewport_h);

	const Vec3d& Anchor() const { return anchor_; }
	size_t LoadedChunkCount() const { return chunks_.size(); }

private:
	struct Chunk {
		std::array<BlockCell, kChunkSize * kChunkSize> cells{};
		std::vector<Triangle> cached_triangles;
		bool mesh_dirty = true;
	};

	static int32_t FloorDiv(int32_t a, int32_t b);
	static int32_t FloorMod(int32_t a, int32_t b);

	Chunk& GetOrCreateChunk(int32_t cx, int32_t cy) const;
	void RebuildChunkMesh(ChunkCoord coord, Chunk& chunk) const;
	void AppendBlockTriangles(std::vector<Triangle>& dst, int32_t gx, int32_t gy, const BlockCell& cell) const;

	Vec3d anchor_;
	std::vector<BlockDef> block_defs_;
	GeneratorFn generator_;
	mutable std::unordered_map<ChunkCoord, Chunk, ChunkCoordHash> chunks_;
	std::vector<StaticBox2D> static_obstacles_;
};

} // namespace dg4
