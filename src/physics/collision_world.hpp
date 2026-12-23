#pragma once

#include "core/events.hpp"
#include "core/math.hpp"

namespace dg4 {

// Decoupled spatial query & digging interface between Physics/Pod and Terrain.
class ICollisionWorld {
public:
	virtual ~ICollisionWorld() = default;

	virtual bool IsCollidable(const Vec3d& world_pos) const = 0;
	virtual Vec2i WorldToCell(const Vec3d& world_pos) const = 0;
	virtual Vec3d CellCenter(const Vec2i& cell) const = 0;
	virtual bool HasBlock(const Vec2i& cell) const = 0;
	virtual bool SetBlockDigState(const Vec2i& cell, DigDirection dir, double progress) = 0;
	virtual double GetBlockDigProgress(const Vec2i& cell) const = 0;
	virtual DigDirection GetBlockDigDirection(const Vec2i& cell) const = 0;
	virtual bool DestroyBlock(const Vec2i& cell, uint16_t* out_destroyed_type = nullptr) = 0;
};

} // namespace dg4
