#include "test_harness.hpp"

#include "render/render_scene.hpp"
#include "tools/physics_visualizer/scenarios/debug_overlay.hpp"
#include "tools/physics_visualizer/scenarios/scenario.hpp"

#include <iostream>
#include <string>
#include <vector>

namespace dg4_test {

using namespace dg4;

void TestAllPhysicsScenarios() {
	std::cout << "[TEST] Shared Physics Simulation Scenarios (+ 3D Debug Overlay)...\n";
	RenderScene scene;
	PhysicsDebugOverlay overlay;
	overlay.RegisterMaterials(scene);

	const auto& all = GetAllPhysicsScenarios();
	EXPECT_TRUE(!all.empty());
	for (size_t i = 0; i < all.size(); ++i) {
		EXPECT_TRUE(all[i].id == static_cast<int>(i) + 1);
		EXPECT_TRUE(!all[i].slug.empty());
		EXPECT_TRUE(!all[i].category.empty());
		EXPECT_TRUE(FindScenarioIndex(all[i].slug) == i);
		EXPECT_TRUE(FindScenarioIndex(std::to_string(all[i].id)) == i);

		std::string report;
		const bool ok = RunScenarioHeadless(i, scene, "assets", report);
		std::cout << "  " << report << "\n";
		EXPECT_TRUE(ok);
	}
	EXPECT_TRUE(!FilterScenariosByCategory("Digging").empty());

	World w(123);
	w.InitRenderResources(scene, "assets");
	ScenarioRunner runner;
	runner.LoadScenario(3, w);
	for (int f = 0; f < 100; ++f) {
		runner.Step(1.0 / 60.0, w, XYBounds{ -80, 80, -80, 80 });
	}
	std::vector<Triangle> overlay_tris;
	overlay.EmitTriangles(overlay_tris, w);
	EXPECT_TRUE(overlay_tris.size() > 100);
	for (const Triangle& t : overlay_tris) {
		for (int k = 0; k < 3; ++k) EXPECT_TRUE(IsFinite(t.v[k]));
	}
	std::cout << "  Verified 3D physics debug overlay (" << overlay_tris.size() << " finite 3D tris)\n";
}

} // namespace dg4_test
