#include "test_harness.hpp"

#include "core/math.hpp"
#include "core/rng.hpp"

#include <iostream>

namespace dg4_test {

using namespace dg4;

void TestMathAndFp16() {
	std::cout << "[TEST] Math & Conservative FP16...\n";

	const Mat4d m = Translate(Vec3d(3.0, -7.5, 2.25)) * Rotate(Vec3d(0.0, 1.0, 0.0), 0.7) * Rotate(Vec3d(0.0, 0.0, 1.0), -0.4);
	const Mat4d inv_rigid = InverseRigid(m);
	const Mat4d inv_gen = Inverse(m);
	const Mat4d prod1 = m * inv_rigid;
	const Mat4d prod2 = m * inv_gen;

	for (int c = 0; c < 4; ++c) {
		for (int r = 0; r < 4; ++r) {
			const double expected = (c == r) ? 1.0 : 0.0;
			EXPECT_NEAR(prod1[c][r], expected, 1e-12);
			EXPECT_NEAR(prod2[c][r], expected, 1e-12);
		}
	}

	// Verify TransformNormal under non-uniform scale
	const Vec3d tn = TransformNormal(Scale(Vec3d(2.0, 1.0, 1.0)), Normalize(Vec3d(1.0, 1.0, 0.0)));
	const Vec3d expected_n = Normalize(Vec3d(0.5, 1.0, 0.0));
	EXPECT_NEAR(tn.x, expected_n.x, 1e-9);
	EXPECT_NEAR(tn.y, expected_n.y, 1e-9);
	EXPECT_NEAR(tn.z, expected_n.z, 1e-9);

	// Conservative FP16 bounds test across edge cases and 10k random floats
	const float edge_cases[] = {
		0.0f, -0.0f, 1e-7f, -1e-7f, 1e-5f, -1e-5f, 1e-4f, -1e-4f,
		0.1f, -0.1f, 1.0f, -1.0f, 3.14159265f, -3.14159265f,
		2049.0f, -2049.0f, 65504.0f, -65504.0f, 1e6f, -1e6f
	};
	for (float f : edge_cases) {
		const float lo = HalfToFloat(FloatToHalfConservative(f, true));
		const float hi = HalfToFloat(FloatToHalfConservative(f, false));
		EXPECT_TRUE(lo <= f);
		EXPECT_TRUE(hi >= f);
	}

	Rng rng(12345);
	for (int i = 0; i < 10000; ++i) {
		const float f = static_cast<float>(rng.Range(-50000.0, 50000.0));
		const float lo = HalfToFloat(FloatToHalfConservative(f, true));
		const float hi = HalfToFloat(FloatToHalfConservative(f, false));
		EXPECT_TRUE(lo <= f);
		EXPECT_TRUE(hi >= f);
	}
}

} // namespace dg4_test
