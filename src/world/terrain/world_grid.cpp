#include "world/terrain/world_grid.hpp"

#include "world/terrain/world_generator.hpp"

#include <cfloat>
#include <cmath>
#include <memory>

namespace dg4 {

WorldGrid::WorldGrid(const Vec3d& anchor)
	: anchor_(anchor),
	  block_defs_(DiggingGame2WorldGenerator::BuildBlockCatalog()) {
	SetDefaultDiggingGame2Generator(0x20261224ULL);
}

void WorldGrid::SetDefaultDiggingGame2Generator(uint64_t seed) {
	auto gen = std::make_shared<DiggingGame2WorldGenerator>(seed);
	SetGenerator([gen](int32_t gx, int32_t gy) -> uint16_t {
		return gen->Sample(gx, gy);
	});
}

void WorldGrid::RegisterDefaultBlocks(RenderScene* scene, const std::string& texture_dir) {
	if (!scene) return;

	for (BlockDef& def : block_defs_) {
		if (!def.solid || def.texture_file.empty()) continue;

		Material mtl;
		mtl.diffuse_texture = scene->LoadTexture(texture_dir + "/" + def.texture_file);
		mtl.alpha = 1.0f;
		if (def.id == static_cast<uint16_t>(BlockType::Lava)) {
			mtl.specular = Vec3f(0.45f, 0.25f, 0.15f);
			mtl.specular_exp = 16.0f;
		} else if (def.id == static_cast<uint16_t>(BlockType::Crystal) ||
		           def.id == static_cast<uint16_t>(BlockType::Emerald) ||
		           def.id == static_cast<uint16_t>(BlockType::Ruby) ||
		           def.id == static_cast<uint16_t>(BlockType::Sapphire) ||
		           def.id == static_cast<uint16_t>(BlockType::Diamond)) {
			mtl.specular = Vec3f(0.65f);
			mtl.specular_exp = 64.0f;
		} else if (def.id == static_cast<uint16_t>(BlockType::Gold) ||
		           def.id == static_cast<uint16_t>(BlockType::Silver) ||
		           def.id == static_cast<uint16_t>(BlockType::Copper) ||
		           def.id == static_cast<uint16_t>(BlockType::Iron)) {
			mtl.specular = Vec3f(0.48f);
			mtl.specular_exp = 36.0f;
		} else {
			mtl.specular = Vec3f(0.15f);
			mtl.specular_exp = 12.0f;
		}

		const int32_t mtl_id = scene->RegisterMaterial("block_" + def.name, mtl);
		def.front_material_id = mtl_id;
		def.side_material_id = mtl_id;
	}

	// Mark existing chunks dirty so they pick up newly registered material IDs
	for (auto& kv : chunks_) {
		kv.second.mesh_dirty = true;
	}
}

const BlockDef& WorldGrid::GetBlockDef(uint16_t block_type) const {
	if (block_type < block_defs_.size()) {
		return block_defs_[block_type];
	}
	return block_defs_[0];
}

void WorldGrid::SetGenerator(GeneratorFn gen) {
	generator_ = std::move(gen);
	chunks_.clear();
}

void WorldGrid::Clear() {
	chunks_.clear();
}

int32_t WorldGrid::FloorDiv(int32_t a, int32_t b) {
	int32_t q = a / b;
	const int32_t r = a % b;
	if (r != 0 && ((r < 0) != (b < 0))) --q;
	return q;
}

int32_t WorldGrid::FloorMod(int32_t a, int32_t b) {
	const int32_t m = a % b;
	return m < 0 ? (m + b) : m;
}

WorldGrid::Chunk& WorldGrid::GetOrCreateChunk(int32_t cx, int32_t cy) const {
	const ChunkCoord coord{ cx, cy };
	auto it = chunks_.find(coord);
	if (it != chunks_.end()) return it->second;

	auto [ins_it, _] = chunks_.emplace(coord, Chunk{});
	Chunk& chunk = ins_it->second;
	for (int ly = 0; ly < kChunkSize; ++ly) {
		for (int lx = 0; lx < kChunkSize; ++lx) {
			const int32_t gx = cx * kChunkSize + lx;
			const int32_t gy = cy * kChunkSize + ly;
			BlockCell& cell = chunk.cells[static_cast<size_t>(ly * kChunkSize + lx)];
			cell.type = generator_ ? generator_(gx, gy) : 0;
			cell.dig_dir = DigDirection::Down;
			cell.dig_progress = 0.0;
		}
	}
	chunk.mesh_dirty = true;
	return chunk;
}

void WorldGrid::SetBlock(const Vec2i& cell, uint16_t block_type) {
	const int32_t cx = FloorDiv(cell.x, kChunkSize);
	const int32_t cy = FloorDiv(cell.y, kChunkSize);
	const int32_t lx = FloorMod(cell.x, kChunkSize);
	const int32_t ly = FloorMod(cell.y, kChunkSize);
	Chunk& chunk = GetOrCreateChunk(cx, cy);
	BlockCell& c = chunk.cells[static_cast<size_t>(ly * kChunkSize + lx)];
	c.type = block_type;
	c.dig_dir = DigDirection::Down;
	c.dig_progress = 0.0;
	chunk.mesh_dirty = true;
}

const BlockCell* WorldGrid::GetCell(const Vec2i& cell) const {
	const int32_t cx = FloorDiv(cell.x, kChunkSize);
	const int32_t cy = FloorDiv(cell.y, kChunkSize);
	const int32_t lx = FloorMod(cell.x, kChunkSize);
	const int32_t ly = FloorMod(cell.y, kChunkSize);
	const Chunk& chunk = GetOrCreateChunk(cx, cy);
	return &chunk.cells[static_cast<size_t>(ly * kChunkSize + lx)];
}

Vec2i WorldGrid::WorldToCell(const Vec3d& world_pos) const {
	return Vec2i(
		static_cast<int32_t>(std::floor((world_pos.x - anchor_.x) / constants::kBlockWidth)),
		static_cast<int32_t>(std::floor((world_pos.y - anchor_.y) / constants::kBlockHeight))
	);
}

Vec3d WorldGrid::CellCenter(const Vec2i& cell) const {
	return Vec3d(
		anchor_.x + (cell.x + 0.5) * constants::kBlockWidth,
		anchor_.y + (cell.y + 0.5) * constants::kBlockHeight,
		0.0
	);
}

bool WorldGrid::HasBlock(const Vec2i& cell) const {
	const BlockCell* c = GetCell(cell);
	return c && c->IsSolid();
}

bool WorldGrid::IsDrillable(const Vec2i& cell) const {
	const BlockCell* c = GetCell(cell);
	if (!c || !c->IsSolid()) return false;
	return GetBlockDef(c->type).drillable;
}

bool WorldGrid::GetBlockSolidBounds(const Vec2i& cell, Vec2d& out_min, Vec2d& out_max) const {
	const BlockCell* c = GetCell(cell);
	if (!c || !c->IsSolid() || c->dig_progress >= 1.0 - 1e-9) return false;

	const double x0 = anchor_.x + cell.x * constants::kBlockWidth;
	const double y0 = anchor_.y + cell.y * constants::kBlockHeight;
	double x1 = x0 + constants::kBlockWidth;
	double y1 = y0 + constants::kBlockHeight;

	switch (c->dig_dir) {
	case DigDirection::Down:
		y1 = y0 + constants::kBlockHeight * (1.0 - c->dig_progress);
		break;
	case DigDirection::Left:
		x1 = x0 + constants::kBlockWidth * (1.0 - c->dig_progress);
		break;
	case DigDirection::Right:
		out_min = Vec2d(x0 + constants::kBlockWidth * c->dig_progress, y0);
		out_max = Vec2d(x1, y1);
		return out_min.x < out_max.x && out_min.y < out_max.y;
	}
	out_min = Vec2d(x0, y0);
	out_max = Vec2d(x1, y1);
	return out_min.x < out_max.x && out_min.y < out_max.y;
}

void WorldGrid::CollectStaticObstacles(const Vec2d& query_min, const Vec2d& query_max,
	std::vector<StaticBox2D>& out_boxes) const {
	for (const StaticBox2D& box : static_obstacles_) {
		if (box.max.x < query_min.x || box.min.x > query_max.x ||
		    box.max.y < query_min.y || box.min.y > query_max.y) {
			continue;
		}
		out_boxes.push_back(box);
	}
}

bool WorldGrid::IsCollidable(const Vec3d& world_pos) const {
	const Vec2i cell = WorldToCell(world_pos);
	const BlockCell* c = GetCell(cell);
	if (!c || !c->IsSolid()) return false;

	const double dx = world_pos.x - (cell.x * constants::kBlockWidth + anchor_.x);
	const double dy = world_pos.y - (cell.y * constants::kBlockHeight + anchor_.y);

	switch (c->dig_dir) {
	case DigDirection::Down:
		return dy <= constants::kBlockHeight * (1.0 - c->dig_progress);
	case DigDirection::Left:
		return dx <= constants::kBlockWidth * (1.0 - c->dig_progress);
	case DigDirection::Right:
		return dx >= constants::kBlockWidth * c->dig_progress;
	}
	return true;
}

bool WorldGrid::SetBlockDigState(const Vec2i& cell, DigDirection dir, double progress) {
	const int32_t cx = FloorDiv(cell.x, kChunkSize);
	const int32_t cy = FloorDiv(cell.y, kChunkSize);
	const int32_t lx = FloorMod(cell.x, kChunkSize);
	const int32_t ly = FloorMod(cell.y, kChunkSize);
	Chunk& chunk = GetOrCreateChunk(cx, cy);
	BlockCell& c = chunk.cells[static_cast<size_t>(ly * kChunkSize + lx)];
	if (!c.IsSolid()) return false;
	c.dig_dir = dir;
	c.dig_progress = Clamp(progress, 0.0, 1.0);
	chunk.mesh_dirty = true;
	return true;
}

double WorldGrid::GetBlockDigProgress(const Vec2i& cell) const {
	const BlockCell* c = GetCell(cell);
	return (c && c->IsSolid()) ? c->dig_progress : 0.0;
}

DigDirection WorldGrid::GetBlockDigDirection(const Vec2i& cell) const {
	const BlockCell* c = GetCell(cell);
	return c ? c->dig_dir : DigDirection::Down;
}

bool WorldGrid::DestroyBlock(const Vec2i& cell, uint16_t* out_destroyed_type) {
	const int32_t cx = FloorDiv(cell.x, kChunkSize);
	const int32_t cy = FloorDiv(cell.y, kChunkSize);
	const int32_t lx = FloorMod(cell.x, kChunkSize);
	const int32_t ly = FloorMod(cell.y, kChunkSize);
	Chunk& chunk = GetOrCreateChunk(cx, cy);
	BlockCell& c = chunk.cells[static_cast<size_t>(ly * kChunkSize + lx)];
	if (!c.IsSolid()) return false;
	if (out_destroyed_type) *out_destroyed_type = c.type;
	c.type = 0;
	c.dig_progress = 0.0;
	chunk.mesh_dirty = true;
	return true;
}

void WorldGrid::AppendBlockTriangles(std::vector<Triangle>& dst, int32_t gx, int32_t gy, const BlockCell& cell) const {
	if (!cell.IsSolid()) return;
	const double p = cell.dig_progress;
	if (p >= 1.0 - 1e-9) return;

	const BlockDef& def = (cell.type < block_defs_.size()) ? block_defs_[cell.type] : block_defs_[1];

	const Vec3d base_pos = anchor_ + Vec3d(constants::kBlockWidth * gx, constants::kBlockHeight * gy, 0.0);
	const Vec3d full_size(
		constants::kBlockWidth - constants::kBlockGap,
		constants::kBlockHeight - constants::kBlockGap,
		constants::kBlockDepth);

	Vec3d size = full_size;
	Vec3d extra_offset(0.0);
	switch (cell.dig_dir) {
	case DigDirection::Down:
		size.y = full_size.y * (1.0 - p);
		break;
	case DigDirection::Left:
		size.x = full_size.x * (1.0 - p);
		break;
	case DigDirection::Right:
		size.x = full_size.x * (1.0 - p);
		extra_offset.x = full_size.x * p;
		break;
	}

	auto tris = MakeCubeTriangles(size * 0.5, def.side_material_id);
	const Mat4d xform = Translate(base_pos + extra_offset + size * 0.5);

	for (int i = 0; i < static_cast<int>(tris.size()); ++i) {
		tris[static_cast<size_t>(i)].material_id = (i == 2 || i == 3) ? def.front_material_id : def.side_material_id;
	}

	// Exact CSRT UV clipping so textures peel away cleanly as the pod digs into the block
	if (p > 0.0) {
		const float pf = static_cast<float>(p);
		switch (cell.dig_dir) {
		case DigDirection::Down:
			for (int i : { 2, 3, 4, 5, 8, 9, 10, 11 }) {
				for (int j = 0; j < 3; ++j) {
					if (tris[static_cast<size_t>(i)].uv[j].y == 0.0f) {
						tris[static_cast<size_t>(i)].uv[j].y = pf;
					}
				}
			}
			break;
		case DigDirection::Left:
			for (int i : { 0, 1, 2, 3, 6, 7 }) {
				for (int j = 0; j < 3; ++j) {
					if (tris[static_cast<size_t>(i)].uv[j].x == 1.0f) {
						tris[static_cast<size_t>(i)].uv[j].x = 1.0f - pf;
					}
				}
			}
			for (int i : { 10, 11 }) {
				for (int j = 0; j < 3; ++j) {
					if (tris[static_cast<size_t>(i)].uv[j].x == 0.0f) {
						tris[static_cast<size_t>(i)].uv[j].x = pf;
					}
				}
			}
			break;
		case DigDirection::Right:
			for (int i : { 0, 1, 2, 3, 6, 7 }) {
				for (int j = 0; j < 3; ++j) {
					if (tris[static_cast<size_t>(i)].uv[j].x == 0.0f) {
						tris[static_cast<size_t>(i)].uv[j].x = pf;
					}
				}
			}
			for (int i : { 10, 11 }) {
				for (int j = 0; j < 3; ++j) {
					if (tris[static_cast<size_t>(i)].uv[j].x == 1.0f) {
						tris[static_cast<size_t>(i)].uv[j].x = 1.0f - pf;
					}
				}
			}
			break;
		}
	}

	EmitTransformedTriangles(dst, tris, xform);
}

void WorldGrid::RebuildChunkMesh(ChunkCoord coord, Chunk& chunk) const {
	chunk.cached_triangles.clear();
	for (int ly = 0; ly < kChunkSize; ++ly) {
		for (int lx = 0; lx < kChunkSize; ++lx) {
			const BlockCell& cell = chunk.cells[static_cast<size_t>(ly * kChunkSize + lx)];
			if (!cell.IsSolid()) continue;
			AppendBlockTriangles(chunk.cached_triangles, coord.cx * kChunkSize + lx, coord.cy * kChunkSize + ly, cell);
		}
	}
	chunk.mesh_dirty = false;
}

void WorldGrid::EmitVisibleTriangles(std::vector<Triangle>& dst, const XYBounds& bounds) {
	const int32_t x_mn = static_cast<int32_t>(std::floor((bounds.x_min - anchor_.x) / constants::kBlockWidth)) - 1;
	const int32_t x_mx = static_cast<int32_t>(std::ceil((bounds.x_max - anchor_.x) / constants::kBlockWidth)) + 1;
	const int32_t y_mn = static_cast<int32_t>(std::floor((bounds.y_min - anchor_.y) / constants::kBlockHeight)) - 1;
	const int32_t y_mx = static_cast<int32_t>(std::ceil((bounds.y_max - anchor_.y) / constants::kBlockHeight)) + 1;

	const int32_t cx_mn = FloorDiv(x_mn, kChunkSize);
	const int32_t cx_mx = FloorDiv(x_mx, kChunkSize);
	const int32_t cy_mn = FloorDiv(y_mn, kChunkSize);
	const int32_t cy_mx = FloorDiv(y_mx, kChunkSize);

	// Fast path: if the entire chunk is inside [x_mn..x_mx] x [y_mn..y_mx], reuse chunk.cached_triangles.
	// For boundary chunks, emit only the cells inside the visible XY range to keep triangle count tight (just like CSRT).
	for (int32_t cy = cy_mn; cy <= cy_mx; ++cy) {
		for (int32_t cx = cx_mn; cx <= cx_mx; ++cx) {
			Chunk& chunk = GetOrCreateChunk(cx, cy);
			const int32_t gx0 = cx * kChunkSize;
			const int32_t gy0 = cy * kChunkSize;
			const int32_t gx1 = gx0 + kChunkSize - 1;
			const int32_t gy1 = gy0 + kChunkSize - 1;

			if (gx0 >= x_mn && gx1 <= x_mx && gy0 >= y_mn && gy1 <= y_mx) {
				if (chunk.mesh_dirty) {
					RebuildChunkMesh(ChunkCoord{ cx, cy }, chunk);
				}
				dst.insert(dst.end(), chunk.cached_triangles.begin(), chunk.cached_triangles.end());
			} else {
				const int32_t lx0 = std::max(0, x_mn - gx0);
				const int32_t lx1 = std::min(kChunkSize - 1, x_mx - gx0);
				const int32_t ly0 = std::max(0, y_mn - gy0);
				const int32_t ly1 = std::min(kChunkSize - 1, y_mx - gy0);
				for (int32_t ly = ly0; ly <= ly1; ++ly) {
					for (int32_t lx = lx0; lx <= lx1; ++lx) {
						const BlockCell& cell = chunk.cells[static_cast<size_t>(ly * kChunkSize + lx)];
						if (!cell.IsSolid()) continue;
						AppendBlockTriangles(dst, gx0 + lx, gy0 + ly, cell);
					}
				}
			}
		}
	}
}

XYBounds WorldGrid::ComputeVisibleXYBounds(const CameraState& camera, int viewport_w, int viewport_h) {
	const Vec3d dir = SafeNormalize(camera.direction, Vec3d(0.0, 0.0, -1.0));
	const Vec3d up = SafeNormalize(camera.up, Vec3d(0.0, 1.0, 0.0));
	const Vec3d dx = SafeNormalize(Cross(dir, up), Vec3d(1.0, 0.0, 0.0));
	const double aspect = (viewport_w > 0) ? (static_cast<double>(viewport_h) / static_cast<double>(viewport_w)) : (9.0 / 16.0);
	const Vec3d dy = SafeNormalize(Cross(dir, dx), Vec3d(0.0, -1.0, 0.0)) * aspect;
	const Vec3d pos = camera.position;
	const Vec3d center = pos + dir / std::tan(camera.fov * 0.5);

	XYBounds out{ DBL_MAX, -DBL_MAX, DBL_MAX, -DBL_MAX };
	const Vec3d corners[4] = {
		center - dx - dy,
		center - dx + dy,
		center + dx - dy,
		center + dx + dy
	};
	for (const Vec3d& target : corners) {
		const Vec3d rdir = target - pos;
		if (std::abs(rdir.z) < 1e-6) continue;
		const Vec3d hit = pos - rdir * (pos.z / rdir.z);
		out.x_min = std::min(out.x_min, hit.x);
		out.x_max = std::max(out.x_max, hit.x);
		out.y_min = std::min(out.y_min, hit.y);
		out.y_max = std::max(out.y_max, hit.y);
	}
	if (out.x_min > out.x_max) {
		out = XYBounds{ pos.x - 40.0, pos.x + 40.0, pos.y - 30.0, pos.y + 30.0 };
	}
	return out;
}

} // namespace dg4
