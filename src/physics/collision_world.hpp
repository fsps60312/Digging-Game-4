#pragma once

#include "core/events.hpp"
#include "core/math.hpp"

#include <vector>

namespace dg4 {

struct StaticBox2D {
	Vec2d min;
	Vec2d max;
};

// Decoupled spatial query & digging interface between Physics/Pod and Terrain.
class ICollisionWorld {
public:
	virtual ~ICollisionWorld() = default;

	virtual bool IsCollidable(const Vec3d& world_pos) const = 0;
	virtual Vec2i WorldToCell(const Vec3d& world_pos) const = 0;
	virtual Vec3d CellCenter(const Vec2i& cell) const = 0;
	virtual bool HasBlock(const Vec2i& cell) const = 0;
	virtual bool IsDrillable(const Vec2i& cell) const { return HasBlock(cell); }
	// Returns the exact solid 2D XY AABB of `cell` (accounting for active dig progress), or false if empty.
	virtual bool GetBlockSolidBounds(const Vec2i& cell, Vec2d& out_min, Vec2d& out_max) const = 0;
	// Collects indestructible non-grid static 2D obstacles overlapping [query_min, query_max] (e.g. guardrails).
	virtual void CollectStaticObstacles(const Vec2d& query_min, const Vec2d& query_max,
		std::vector<StaticBox2D>& out_boxes) const {
		(void)query_min; (void)query_max; (void)out_boxes;
	}
	virtual bool SetBlockDigState(const Vec2i& cell, DigDirection dir, double progress) = 0;
	virtual double GetBlockDigProgress(const Vec2i& cell) const = 0;
	virtual DigDirection GetBlockDigDirection(const Vec2i& cell) const = 0;
	virtual bool DestroyBlock(const Vec2i& cell, uint16_t* out_destroyed_type = nullptr) = 0;
};

} // namespace dg4
