#pragma once

#include "world/terrain/block_types.hpp"

#include <array>
#include <cstdint>
#include <vector>

namespace dg4 {

// Faithful C++23 port of Digging Game 2's depth-stratified normal-distribution block generator
// (Block.cs + Normal Distribute.cs), adapted for lazy chunked WorldGrid queries via stateless
// deterministic SplitMix64 coordinate hashing.
class DiggingGame2WorldGenerator {
public:
	static constexpr int32_t kWorldWidth      = 100; // gx in [-50, +49]
	static constexpr int32_t kWorldHeight     = 300; // depth in [0, 299]
	static constexpr int32_t kWorldMinX       = -50;
	static constexpr int32_t kWorldMaxX       = 49;
	static constexpr int32_t kSurfaceCellY    = -5;  // top face at y = -24.0 (matching GasStation)
	static constexpr double  kCaveProbability = 0.20;

	// Surface station foundation X cells (matching Digging Game 2 locations 20, 35, 50, 65, 80 shifted by -50)
	static constexpr std::array<int32_t, 5> kStationCellXs = { -30, -15, 0, 15, 30 };

	explicit DiggingGame2WorldGenerator(uint64_t seed = 0x20261224ULL);

	// Returns the BlockType ID (uint16_t) at world cell (gx, gy).
	uint16_t Sample(int32_t gx, int32_t gy) const;

	// Returns the normalized weight of `type` at underground `depth` in [0, kWorldHeight-1].
	double WeightAtDepth(BlockType type, int32_t depth) const;

	// Builds the canonical 17-entry (Empty + 16 Digging Game 2 blocks) BlockDef catalog.
	static std::vector<BlockDef> BuildBlockCatalog();

	uint64_t Seed() const { return seed_; }

private:
	static constexpr size_t kBlockCount = static_cast<size_t>(BlockType::Count);

	// Precomputed exact Digging Game 2 normal-distribution PDF weights & cumulative tables per depth
	uint64_t seed_ = 0;
	std::vector<std::array<double, kBlockCount>> weights_; // [depth][block_id]
	std::vector<std::array<double, kBlockCount>> cdf_;     // [depth][block_id], cumulative
};

} // namespace dg4
