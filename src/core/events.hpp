#pragma once

#include "core/math.hpp"

#include <cstdint>
#include <vector>

namespace dg4 {

enum class DigDirection : uint8_t {
	Down = 0,
	Left = 1,
	Right = 2,
};

struct GravelSpawnEvent {
	Vec3d position;
	Vec3d velocity;
};

struct FumeSpawnEvent {
	Vec3d position;
	Vec3d velocity;
	double initial_radius = 0.1;
	double final_radius = 1.5;
	double initial_alpha = 0.1;
	double duration = 3.0;
};

struct BlockDestroyedEvent {
	Vec2i cell;
	uint16_t block_type = 0;
};

struct PodImpactEvent {
	Vec3d position;
	double impulse_magnitude = 0.0;
};

// Flat per-step event queues (zero virtual dispatch overhead, trivially inspectable in tests)
struct WorldEvents {
	std::vector<GravelSpawnEvent> gravel_spawns;
	std::vector<FumeSpawnEvent> fume_spawns;
	std::vector<BlockDestroyedEvent> blocks_destroyed;
	std::vector<PodImpactEvent> pod_impacts;

	void Clear() {
		gravel_spawns.clear();
		fume_spawns.clear();
		blocks_destroyed.clear();
		pod_impacts.clear();
	}
};

} // namespace dg4
