#include "tools/physics_visualizer/scenarios/cases/scenario_cases.hpp"

#include <sstream>

namespace dg4 {
namespace scenarios {

PhysicsScenario MakeSeamDigScenario() {
	return PhysicsScenario{
		0, "seam-dig", "Digging",
		"Seam-Edge Vertical Dig",
		"Starts near a block seam (x=0.2), lands, folds 50-blade drill down, and digs a vertical shaft.",
		6.0, 404,
		[](World& w) {
			w.Terrain().SetGenerator([](int32_t x, int32_t y) -> uint16_t {
				return (y <= -5 || x <= -15 || x >= 15) ? 1 : 0;
			});
			w.PlayerPod().ResetPose(Vec3d(0.2, -19.0, 0.0), Vec3d(0.0), 0.0, 0.0);
		},
		[](double t, const World&) {
			PodControlInput c;
			if (t >= 1.2) c.brake = true;
			return c;
		},
		[](const World& w, const ScenarioMetrics& m, std::string& out) {
			const auto& p = w.PlayerPod().Body().position;
			const bool ok = m.all_finite && m.blocks_destroyed >= 2 && p.y < -33.0 && m.max_gravels > 20;
			std::ostringstream oss;
			oss << "pos=(" << p.x << "," << p.y << ") dug=" << m.blocks_destroyed
			    << " max_gravel3d=" << m.max_gravels;
			out = oss.str();
			return ok;
		}
	};
}

} // namespace scenarios
} // namespace dg4
