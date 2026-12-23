#pragma once

#include <cstdint>

namespace dg4 {

// Deterministic, zero-global-state PRNG (SplitMix64 + xoshiro256++)
class Rng {
public:
	explicit Rng(uint64_t seed = 0x20261223CAFEBABEULL) {
		Seed(seed);
	}

	void Seed(uint64_t seed) {
		auto splitmix = [&]() -> uint64_t {
			uint64_t z = (seed += 0x9E3779B97F4A7C15ULL);
			z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ULL;
			z = (z ^ (z >> 27)) * 0x94D049BB133111EBULL;
			return z ^ (z >> 31);
		};
		for (int i = 0; i < 4; ++i) s_[i] = splitmix();
	}

	uint64_t NextU64() {
		const uint64_t result = RotL(s_[0] + s_[3], 23) + s_[0];
		const uint64_t t = s_[1] << 17;
		s_[2] ^= s_[0];
		s_[3] ^= s_[1];
		s_[1] ^= s_[2];
		s_[0] ^= s_[3];
		s_[2] ^= t;
		s_[3] = RotL(s_[3], 45);
		return result;
	}

	uint32_t NextU32() {
		return static_cast<uint32_t>(NextU64() >> 32);
	}

	// Uniform double in [0, 1)
	double NextDouble() {
		return static_cast<double>(NextU64() >> 11) * (1.0 / 9007199254740992.0);
	}

	double Range(double lo, double hi) {
		return lo + (hi - lo) * NextDouble();
	}

private:
	static constexpr uint64_t RotL(uint64_t x, int k) {
		return (x << k) | (x >> (64 - k));
	}

	uint64_t s_[4]{};
};

} // namespace dg4
