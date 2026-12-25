#include "tools/physics_visualizer/scenarios/cases/scenario_cases.hpp"

#include <sstream>

namespace dg4 {
namespace scenarios {

PhysicsScenario MakeHoverSlalomScenario() {
	return PhysicsScenario{
		0, "hover-slalom", "Flight",
		"Hover & Slalom Flight",
		"Takes off via counter-rotating propeller lift and weaves past suspended floating obstacles.",
		5.5, 606,
		[](World& w) {
			w.Terrain().SetGenerator([](int32_t x, int32_t y) -> uint16_t {
				if (y <= -5 || y >= 12 || x <= -15 || x >= 15) return 1;
				if ((x == 2 && y == -2) || (x == -2 && y == 1)) return 1;
				return 0;
			});
			w.PlayerPod().ResetPose(Vec3d(3.0, -21.0, 0.0), Vec3d(0.0), 0.0, 0.0);
		},
		[](double t, const World& w) {
			PodControlInput c;
			const double y = w.PlayerPod().Body().position.y;
			const double vy = w.PlayerPod().Body().velocity.y;
			c.thrust = (t >= 0.4) && ((y + 0.5 * vy) < 0.0);
			if (t >= 1.2 && t < 2.6) c.right = true;
			else if (t >= 2.8 && t < 4.5) c.left = true;
			return c;
		},
		[](const World& w, const ScenarioMetrics& m, std::string& out) {
			const bool ok = m.all_finite && (m.max_y > -5.0) && (m.max_x - m.min_x > 3.0) &&
			                (w.PlayerPod().Body().position.y > -12.0);
			std::ostringstream oss;
			oss << "y_end=" << w.PlayerPod().Body().position.y << " y_max=" << m.max_y
			    << " dx=" << (m.max_x - m.min_x)
			    << " prop_omega=" << w.PlayerPod().PropellerOmega();
			out = oss.str();
			return ok;
		}
	};
}

} // namespace scenarios
} // namespace dg4
