#include "test_harness.hpp"

#include <iostream>

int main() {
	using namespace dg4_test;

	TestMathAndFp16();
	TestVersioningAndDocs();
	TestFullPerimeterCollision2D();
	TestPngAndObjLoaders();
	TestBvh4Parity();
	TestHudOverlay();
	TestSkyAndLandscape();
	TestPodHeadlightsAndSmoothNormals();
	TestDiggingGame2WorldGeneration();
	TestPhysicsLandingFlightDiggingAnd3DParticles();
	TestAllPhysicsScenarios();
	TestPerformanceRegressionBudgets();
	TestDemoRecorderAndAgent();
	TestTrafficCones3DPhysics();
	TestGuardRailsLShapeAndFlightPass();

	if (FailureCount() == 0) {
		std::cout << "\nALL HEADLESS TESTS PASSED!\n";
		return 0;
	}
	std::cerr << "\nTESTS FAILED: " << FailureCount() << " assertion(s) failed.\n";
	return 1;
}
