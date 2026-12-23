#pragma once

#include <cstdint>
#include <string>

namespace dg4 {

// All 16 Digging Game 2 terrain & ore block types (plus Empty = 0).
// Note: Soil is ID 1 so custom physics scenarios returning `1` always receive a solid drillable block.
enum class BlockType : uint16_t {
	Empty    = 0,
	Soil     = 1,
	Coal     = 2,
	Sulfur   = 3,
	Copper   = 4,
	Iron     = 5,
	Crystal  = 6,
	Jadeite  = 7,
	Silver   = 8,
	Gold     = 9,
	Emerald  = 10,
	Ruby     = 11,
	Sapphire = 12,
	Diamond  = 13,
	Lava     = 14,
	Rock     = 15,
	Ground   = 16, // Indestructible station foundations & world border bedrock
	Count    = 17
};

struct BlockDef {
	uint16_t id = 0;
	std::string name;
	std::string texture_file;
	int32_t front_material_id = 0;
	int32_t side_material_id = 0;
	double hardness = 1.0; // Digging Game 2 hardness metadata (Ground=-1, Rock=50000, Soil=0, ores=(i-2)^4)
	int64_t value = 0;     // Digging Game 2 ore price (0..10,000,000)
	bool solid = true;
	bool drillable = true;
};

} // namespace dg4
