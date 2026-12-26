#pragma once

#include <cmath>
#include <iostream>

namespace dg4_test {

inline int& FailureCount() {
	static int failures = 0;
	return failures;
}

inline void RecordFailure(const char* file, int line, const char* expr) {
	std::cerr << "[FAIL] " << file << ":" << line << " -> " << expr << "\n";
	++FailureCount();
}

inline void RecordNearFailure(const char* file, int line, double va, double vb, double eps) {
	std::cerr << "[FAIL] " << file << ":" << line << " -> |" << va << " - " << vb << "| > " << eps << "\n";
	++FailureCount();
}

void TestMathAndFp16();
void TestVersioningAndDocs();
void TestFullPerimeterCollision2D();
void TestPngAndObjLoaders();
void TestBvh4Parity();
void TestHudOverlay();
void TestSkyAndLandscape();
void TestPodHeadlightsAndSmoothNormals();
void TestDiggingGame2WorldGeneration();
void TestPhysicsLandingFlightDiggingAnd3DParticles();
void TestAllPhysicsScenarios();
void TestPerformanceRegressionBudgets();
void TestDemoRecorderAndAgent();
void TestTrafficCones3DPhysics();
void TestGuardRailsLShapeAndFlightPass();

} // namespace dg4_test

#define EXPECT_TRUE(cond) \
	do { \
		if (!(cond)) { \
			::dg4_test::RecordFailure(__FILE__, __LINE__, #cond); \
		} \
	} while (false)

#define EXPECT_NEAR(a, b, eps) \
	do { \
		const double _va = static_cast<double>(a); \
		const double _vb = static_cast<double>(b); \
		if (!(std::abs(_va - _vb) <= (eps))) { \
			::dg4_test::RecordNearFailure(__FILE__, __LINE__, _va, _vb, (eps)); \
		} \
	} while (false)
