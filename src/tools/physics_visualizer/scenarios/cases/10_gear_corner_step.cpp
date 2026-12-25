#include "tools/physics_visualizer/scenarios/cases/scenario_cases.hpp"

#include <sstream>

namespace dg4 {
namespace scenarios {

PhysicsScenario MakeGearCornerStepScenario() {
	return PhysicsScenario{
		0, "gear-corner-step", "Tracks",
		"Gear Diagonal Corner Drive",
		"Drives pod across a jagged stepped gap so circular track gears strike block corners at ~45 deg diagonals.",
		5.5, 1010,
		[](World& w) {
			w.Terrain().SetGenerator([](int32_t x, int32_t y) -> uint16_t {
				if (y <= -6) return 1;
				if (x <= -12 || x >= 15) return 1;
				if (y == -5 && x != 0) return 1;
				return 0;
			});
			w.PlayerPod().ResetPose(Vec3d(-12.0, -21.0, 0.0), Vec3d(0.0), 0.0, 0.0);
		},
		[](double t, const World&) {
			PodControlInput c;
			if (t >= 0.5 && t < 4.5) c.right = true;
			return c;
		},
		[](const World& w, const ScenarioMetrics& m, std::string& out) {
			const auto& p = w.PlayerPod().Body().position;
			const bool ok = m.all_finite && m.ever_on_ground && (m.max_x > 2.0) && (p.y > -30.0);
			std::ostringstream oss;
			oss << "x=-12->" << p.x << " max_x=" << m.max_x << " y=" << p.y
			    << " peak_|theta|=" << m.peak_abs_theta;
			out = oss.str();
			return ok;
		}
	};
}

} // namespace scenarios
} // namespace dg4
