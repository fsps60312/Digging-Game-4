#include "tools/physics_visualizer/scenarios/cases/scenario_cases.hpp"

#include <sstream>

namespace dg4 {
namespace scenarios {

PhysicsScenario MakeSpinningRicochetScenario() {
	return PhysicsScenario{
		0, "spinning-ricochet", "Collision",
		"Spinning OBB Ricochet",
		"Launches a fast-spinning pod (omega=4.5, vx=11) into a stepped chamber testing full-perimeter OBB impulses.",
		4.5, 1111,
		[](World& w) {
			w.Terrain().SetGenerator([](int32_t x, int32_t y) -> uint16_t {
				if (y <= -5 || y >= 4) return 1;
				if (x <= -3 || x >= 4) return 1;
				if (x == 3 && y == -4) return 1;
				return 0;
			});
			w.PlayerPod().ResetPose(Vec3d(-6.0, -2.0, 0.0), Vec3d(11.0, 4.0, 0.0), 0.4, 4.5);
		},
		[](double /*t*/, const World&) { return PodControlInput{}; },
		[](const World& w, const ScenarioMetrics& m, std::string& out) {
			const auto& p = w.PlayerPod().Body().position;
			const bool inside = (m.min_x > -12.5) && (m.max_x < 24.5) && (p.y > -25.0) && (m.max_y < 24.5);
			const bool ok = m.all_finite && inside && m.pod_impacts >= 2;
			std::ostringstream oss;
			oss << "x=[" << m.min_x << "," << m.max_x << "] impacts=" << m.pod_impacts
			    << " end=(" << p.x << "," << p.y << ") min_dt=" << m.min_dt;
			out = oss.str();
			return ok;
		}
	};
}

} // namespace scenarios
} // namespace dg4
