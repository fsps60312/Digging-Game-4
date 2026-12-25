#include "tools/physics_visualizer/scenarios/cases/scenario_cases.hpp"

#include <sstream>

namespace dg4 {
namespace scenarios {

PhysicsScenario MakeHorizontalDigScenario() {
	return PhysicsScenario{
		0, "horizontal-dig", "Digging",
		"Horizontal Digging (R & L)",
		"Digs horizontally right into a wall, reverses facing 180 deg, and digs horizontally left.",
		10.0, 505,
		[](World& w) {
			w.Terrain().SetGenerator([](int32_t x, int32_t y) -> uint16_t {
				if (y <= -5) return 1;
				if (y == -4 && (x <= -1 || x >= 1)) return 1;
				return 0;
			});
			w.PlayerPod().ResetPose(Vec3d(3.0, -21.0, 0.0), Vec3d(0.0), 0.0, 0.0);
		},
		[](double t, const World&) {
			PodControlInput c;
			if (t >= 0.8 && t < 3.6) c.right = true;
			else if (t >= 4.0) c.left = true;
			return c;
		},
		[](const World& /*w*/, const ScenarioMetrics& m, std::string& out) {
			const bool ok = m.all_finite && m.blocks_destroyed >= 2 && (m.max_x > 8.0) && (m.min_x < -2.0) && m.max_gravels > 20;
			std::ostringstream oss;
			oss << "x_range=[" << m.min_x << "," << m.max_x << "] dug=" << m.blocks_destroyed
			    << " max_gravel3d=" << m.max_gravels;
			out = oss.str();
			return ok;
		}
	};
}

} // namespace scenarios
} // namespace dg4
