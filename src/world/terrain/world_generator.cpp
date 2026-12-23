#include "world/terrain/world_generator.hpp"

#include "core/constants.hpp"

#include <cmath>

namespace dg4 {
namespace {

// Exact port of Digging Game 2's Normal_Distribute class (Normal Distribute.cs)
struct NormalDistribute {
	double average = 0.0;
	double std_dev = 0.0;
	double ratio = 0.0;

	double RawValueOf(double v) const {
		if (std_dev == 0.0) {
			return (v >= average - 0.5 && v <= average + 0.5) ? ratio : 0.0;
		}
		const double diff = v - average;
		return ratio * std::exp(-(diff * diff) / (2.0 * std_dev * std_dev)) /
		       (std_dev * std::sqrt(constants::kTwoPi));
	}

	static NormalDistribute Create(int32_t range_min, int32_t range_max, double magnification,
		double avg_norm, double std_norm, double target_ratio) {
		NormalDistribute d;
		d.average = avg_norm * magnification;
		d.std_dev = std_norm * magnification;
		d.ratio = 1.0;
		if (d.std_dev == 0.0) {
			d.ratio = target_ratio;
		} else {
			double area = 0.0;
			for (int32_t i = range_min; i <= range_max; ++i) {
				area += d.RawValueOf(static_cast<double>(i) + 0.5);
			}
			d.ratio = (area > 0.0) ? (target_ratio / area) : 0.0;
		}
		return d;
	}
};

// Stateless deterministic SplitMix64 hash producing two independent uniform doubles in [0, 1)
inline uint64_t SplitMix64(uint64_t x) {
	x += 0x9E3779B97F4A7C15ULL;
	x = (x ^ (x >> 30)) * 0xBF58476D1CE4E5B9ULL;
	x = (x ^ (x >> 27)) * 0x94D049BB133111EBULL;
	return x ^ (x >> 31);
}

inline double U64ToUnitDouble(uint64_t u) {
	return static_cast<double>(u >> 11) * (1.0 / 9007199254740992.0);
}

bool IsStationFoundationX(int32_t gx) {
	for (int32_t sx : DiggingGame2WorldGenerator::kStationCellXs) {
		if (gx == sx) return true;
	}
	return false;
}

} // namespace

std::vector<BlockDef> DiggingGame2WorldGenerator::BuildBlockCatalog() {
	std::vector<BlockDef> defs(static_cast<size_t>(BlockType::Count));

	auto set = [&](BlockType t, const char* name, const char* tex,
		double hardness, int64_t value, bool solid, bool drillable) {
		BlockDef& d = defs[static_cast<size_t>(t)];
		d.id = static_cast<uint16_t>(t);
		d.name = name;
		d.texture_file = tex;
		d.hardness = hardness;
		d.value = value;
		d.solid = solid;
		d.drillable = drillable;
	};

	// Exact Digging Game 2 metadata (Block.cs DataBase):
	//   Hardness: Ground=-1, Rock=50000, Soil=0^4, Coal=1^4, Sulfur=2^4, ..., Lava=13^4
	set(BlockType::Empty,    "Empty",    "",             0.0,            0, false, false);
	set(BlockType::Soil,     "Soil",     "Soil.png",     0.0,            0, true,  true);
	set(BlockType::Coal,     "Coal",     "Coal.png",     1.0,           10, true,  true);
	set(BlockType::Sulfur,   "Sulfur",   "Sulfur.png",   16.0,          30, true,  true);
	set(BlockType::Copper,   "Copper",   "Copper.png",   81.0,         100, true,  true);
	set(BlockType::Iron,     "Iron",     "Iron.png",     256.0,        300, true,  true);
	set(BlockType::Crystal,  "Crystal",  "Crystal.png",  625.0,       1000, true,  true);
	set(BlockType::Jadeite,  "Jadeite",  "Jadeite.png",  1296.0,      3000, true,  true);
	set(BlockType::Silver,   "Silver",   "Silver.png",   2401.0,     10000, true,  true);
	set(BlockType::Gold,     "Gold",     "Gold.png",     4096.0,     30000, true,  true);
	set(BlockType::Emerald,  "Emerald",  "Emerald.png",  6561.0,    100000, true,  true);
	set(BlockType::Ruby,     "Ruby",     "Ruby.png",     10000.0,   300000, true,  true);
	set(BlockType::Sapphire, "Sapphire", "Sapphire.png", 14641.0,  1000000, true,  true);
	set(BlockType::Diamond,  "Diamond",  "Diamond.png",  20736.0, 10000000, true,  true);
	set(BlockType::Lava,     "Lava",     "Lava.png",     28561.0,        0, true,  true);
	set(BlockType::Rock,     "Rock",     "Rock.png",     50000.0,        0, true,  true);
	set(BlockType::Ground,   "Ground",   "Ground.png",   -1.0,           0, true,  false);

	return defs;
}

DiggingGame2WorldGenerator::DiggingGame2WorldGenerator(uint64_t seed) : seed_(seed) {
	// Exact Digging Game 2 distributions (Block.cs lines 476-493), Range = [0, kWorldHeight]
	struct DistSpec {
		BlockType type;
		double avg;
		double std_dev;
		double ratio;
	};
	static constexpr DistSpec kSpecs[] = {
		{ BlockType::Ground,   0.50,      0.00,    0.0 },
		{ BlockType::Rock,     1.00,      0.20,  500.0 },
		{ BlockType::Soil,     0.50, 1000000.0, 2000.0 },
		{ BlockType::Coal,     0.20,      0.20,  500.0 },
		{ BlockType::Sulfur,   0.30,      0.18,  400.0 },
		{ BlockType::Copper,   0.40,      0.16,  350.0 },
		{ BlockType::Iron,     0.50,      0.14,  300.0 },
		{ BlockType::Crystal,  0.60,      0.12,  250.0 },
		{ BlockType::Jadeite,  0.70,      0.10,  200.0 },
		{ BlockType::Silver,   0.75,      0.09,  150.0 },
		{ BlockType::Gold,     0.80,      0.08,  100.0 },
		{ BlockType::Emerald,  0.85,      0.07,   70.0 },
		{ BlockType::Ruby,     0.90,      0.06,   50.0 },
		{ BlockType::Sapphire, 0.95,      0.05,   35.0 },
		{ BlockType::Diamond,  1.00,      0.04,   20.0 },
		{ BlockType::Lava,     1.00,      0.15,  500.0 },
	};

	std::array<NormalDistribute, kBlockCount> dists{};
	for (const DistSpec& sp : kSpecs) {
		dists[static_cast<size_t>(sp.type)] = NormalDistribute::Create(
			0, kWorldHeight, static_cast<double>(kWorldHeight), sp.avg, sp.std_dev, sp.ratio);
	}

	weights_.resize(static_cast<size_t>(kWorldHeight));
	cdf_.resize(static_cast<size_t>(kWorldHeight));
	for (int32_t d = 0; d < kWorldHeight; ++d) {
		const double y_mid = static_cast<double>(d) + 0.5;
		double accum = 0.0;
		for (size_t b = 0; b < kBlockCount; ++b) {
			const double w = (b == 0) ? 0.0 : dists[b].RawValueOf(y_mid);
			weights_[static_cast<size_t>(d)][b] = w;
			accum += w;
			cdf_[static_cast<size_t>(d)][b] = accum;
		}
	}
}

double DiggingGame2WorldGenerator::WeightAtDepth(BlockType type, int32_t depth) const {
	if (depth < 0 || depth >= kWorldHeight) return 0.0;
	const size_t b = static_cast<size_t>(type);
	if (b >= kBlockCount) return 0.0;
	return weights_[static_cast<size_t>(depth)][b];
}

uint16_t DiggingGame2WorldGenerator::Sample(int32_t gx, int32_t gy) const {
	const int32_t depth = kSurfaceCellY - gy;

	// Open sky above the surface row
	if (depth < 0) {
		return static_cast<uint16_t>(BlockType::Empty);
	}

	// Indestructible world boundary walls (underground sides & bottom bedrock)
	if (gx < kWorldMinX || gx > kWorldMaxX || depth >= kWorldHeight) {
		return static_cast<uint16_t>(BlockType::Ground);
	}

	// Surface row (depth == 0): solid Soil everywhere except Ground foundations beneath stations
	if (depth == 0) {
		return static_cast<uint16_t>(IsStationFoundationX(gx) ? BlockType::Ground : BlockType::Soil);
	}

	// Underground cell (1 <= depth < 300): deterministic coordinate hash
	const uint64_t coord_key =
		(static_cast<uint64_t>(static_cast<uint32_t>(gx)) << 32u) |
		static_cast<uint64_t>(static_cast<uint32_t>(gy));
	const uint64_t h1 = SplitMix64(seed_ ^ (coord_key * 0x9E3779B97F4A7C15ULL));
	const uint64_t h2 = SplitMix64(h1 ^ 0xD1B54A32D192ED03ULL);

	// 20% natural underground cave pockets (exact Digging Game 2 rule)
	if (U64ToUnitDouble(h1) <= kCaveProbability) {
		return static_cast<uint16_t>(BlockType::Empty);
	}

	const auto& row_cdf = cdf_[static_cast<size_t>(depth)];
	const double total = row_cdf[kBlockCount - 1];
	const double pick = total * U64ToUnitDouble(h2);
	for (size_t b = 1; b < kBlockCount; ++b) {
		if (row_cdf[b] >= pick) {
			return static_cast<uint16_t>(b);
		}
	}
	return static_cast<uint16_t>(BlockType::Soil);
}

} // namespace dg4
