#include "test_harness.hpp"

#include "render/render_scene.hpp"
#include "world/terrain/world_generator.hpp"
#include "world/terrain/world_grid.hpp"

#include <array>
#include <iostream>

namespace dg4_test {

using namespace dg4;

void TestDiggingGame2WorldGeneration() {
	std::cout << "[TEST] Digging Game 2 Depth-Stratified World Generation...\n";

	const auto catalog = DiggingGame2WorldGenerator::BuildBlockCatalog();
	EXPECT_TRUE(catalog.size() == static_cast<size_t>(BlockType::Count));
	EXPECT_TRUE(!catalog[static_cast<size_t>(BlockType::Empty)].solid);
	EXPECT_TRUE(catalog[static_cast<size_t>(BlockType::Ground)].solid);
	EXPECT_TRUE(!catalog[static_cast<size_t>(BlockType::Ground)].drillable);
	EXPECT_TRUE(catalog[static_cast<size_t>(BlockType::Soil)].drillable);
	EXPECT_TRUE(catalog[static_cast<size_t>(BlockType::Coal)].value == 10);
	EXPECT_TRUE(catalog[static_cast<size_t>(BlockType::Copper)].value == 100);
	EXPECT_TRUE(catalog[static_cast<size_t>(BlockType::Gold)].value == 30000);
	EXPECT_TRUE(catalog[static_cast<size_t>(BlockType::Diamond)].value == 10000000);
	EXPECT_NEAR(catalog[static_cast<size_t>(BlockType::Rock)].hardness, 50000.0, 1e-9);
	EXPECT_NEAR(catalog[static_cast<size_t>(BlockType::Ground)].hardness, -1.0, 1e-9);

	DiggingGame2WorldGenerator gen(2026);
	DiggingGame2WorldGenerator gen_same(2026);
	DiggingGame2WorldGenerator gen_other(9999);

	// 1. Sky, surface row, 5 station Ground foundations, and underground borders
	EXPECT_TRUE(gen.Sample(0, -4) == static_cast<uint16_t>(BlockType::Empty));
	EXPECT_TRUE(gen.Sample(-51, -5) == static_cast<uint16_t>(BlockType::Ground));
	EXPECT_TRUE(gen.Sample(50, -5) == static_cast<uint16_t>(BlockType::Ground));
	EXPECT_TRUE(gen.Sample(0, -305) == static_cast<uint16_t>(BlockType::Ground));

	for (int32_t sx : DiggingGame2WorldGenerator::kStationCellXs) {
		EXPECT_TRUE(gen.Sample(sx, DiggingGame2WorldGenerator::kSurfaceCellY) ==
		            static_cast<uint16_t>(BlockType::Ground));
	}
	EXPECT_TRUE(gen.Sample(1, DiggingGame2WorldGenerator::kSurfaceCellY) == static_cast<uint16_t>(BlockType::Soil));
	EXPECT_TRUE(gen.Sample(-1, DiggingGame2WorldGenerator::kSurfaceCellY) == static_cast<uint16_t>(BlockType::Soil));

	// 2. Deterministic sampling + full 100 x 299 underground statistical verification
	std::array<size_t, static_cast<size_t>(BlockType::Count)> total_counts{};
	std::array<size_t, static_cast<size_t>(BlockType::Count)> shallow_counts{};
	std::array<size_t, static_cast<size_t>(BlockType::Count)> mid_counts{};
	std::array<size_t, static_cast<size_t>(BlockType::Count)> deep_counts{};
	size_t diffs = 0;

	for (int32_t depth = 1; depth < DiggingGame2WorldGenerator::kWorldHeight; ++depth) {
		const int32_t gy = DiggingGame2WorldGenerator::kSurfaceCellY - depth;
		for (int32_t gx = DiggingGame2WorldGenerator::kWorldMinX; gx <= DiggingGame2WorldGenerator::kWorldMaxX; ++gx) {
			const uint16_t b = gen.Sample(gx, gy);
			EXPECT_TRUE(b == gen_same.Sample(gx, gy));
			if (b != gen_other.Sample(gx, gy)) ++diffs;
			EXPECT_TRUE(b < static_cast<uint16_t>(BlockType::Count));
			EXPECT_TRUE(b != static_cast<uint16_t>(BlockType::Ground)); // Ground never spawns randomly underground

			++total_counts[b];
			if (depth <= 50) ++shallow_counts[b];
			else if (depth >= 110 && depth <= 170) ++mid_counts[b];
			else if (depth >= 265) ++deep_counts[b];
		}
	}

	const double total_cells = static_cast<double>(DiggingGame2WorldGenerator::kWorldWidth) *
	                           static_cast<double>(DiggingGame2WorldGenerator::kWorldHeight - 1);
	const double cave_ratio = static_cast<double>(total_counts[static_cast<size_t>(BlockType::Empty)]) / total_cells;
	EXPECT_TRUE(cave_ratio > 0.185 && cave_ratio < 0.215);
	EXPECT_TRUE(diffs > 10000);

	// Depth stratification invariants
	EXPECT_TRUE(shallow_counts[static_cast<size_t>(BlockType::Coal)] > 100);
	EXPECT_TRUE(shallow_counts[static_cast<size_t>(BlockType::Diamond)] == 0);
	EXPECT_TRUE(mid_counts[static_cast<size_t>(BlockType::Copper)] > 50);
	EXPECT_TRUE(mid_counts[static_cast<size_t>(BlockType::Iron)] > 50);
	EXPECT_TRUE(mid_counts[static_cast<size_t>(BlockType::Crystal)] > 20);
	EXPECT_TRUE(deep_counts[static_cast<size_t>(BlockType::Diamond)] > 5);
	EXPECT_TRUE(deep_counts[static_cast<size_t>(BlockType::Sapphire)] > 10);
	EXPECT_TRUE(deep_counts[static_cast<size_t>(BlockType::Lava)] > 100);
	EXPECT_TRUE(deep_counts[static_cast<size_t>(BlockType::Rock)] > 100);

	// 3. Verify WorldGrid registers all 16 block textures & IsDrillable() enforces Ground indestructibility
	RenderScene scene;
	WorldGrid grid;
	grid.RegisterDefaultBlocks(&scene, "assets/textures/blocks");
	EXPECT_TRUE(grid.BlockDefCount() == static_cast<size_t>(BlockType::Count));
	EXPECT_TRUE(grid.HasBlock(Vec2i(0, DiggingGame2WorldGenerator::kSurfaceCellY)));
	EXPECT_TRUE(!grid.IsDrillable(Vec2i(0, DiggingGame2WorldGenerator::kSurfaceCellY)));
	EXPECT_TRUE(grid.IsDrillable(Vec2i(1, DiggingGame2WorldGenerator::kSurfaceCellY)));

	std::cout << "  Verified 16 DG2 blocks | cave_ratio=" << cave_ratio
	          << " | coal=" << total_counts[static_cast<size_t>(BlockType::Coal)]
	          << " copper=" << total_counts[static_cast<size_t>(BlockType::Copper)]
	          << " gold=" << total_counts[static_cast<size_t>(BlockType::Gold)]
	          << " diamond=" << total_counts[static_cast<size_t>(BlockType::Diamond)]
	          << " lava=" << total_counts[static_cast<size_t>(BlockType::Lava)]
	          << " rock=" << total_counts[static_cast<size_t>(BlockType::Rock)] << "\n";
}

} // namespace dg4_test
