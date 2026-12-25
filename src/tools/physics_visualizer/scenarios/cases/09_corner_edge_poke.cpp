#include "tools/physics_visualizer/scenarios/cases/scenario_cases.hpp"

#include <sstream>

namespace dg4 {
namespace scenarios {

PhysicsScenario MakeCornerEdgePokeScenario() {
	return PhysicsScenario{
		0, "corner-edge-poke", "Collision",
		"Block Corner vs OBB Edge",
		"Drops pod onto a single block corner aimed at the interior of its bottom edge (between old sample pts).",
		4.5, 909,
		[](World& w) {
			w.Terrain().SetGenerator([](int32_t x, int32_t y) -> uint16_t {
				if (y <= -5 || x <= -15 || x >= 15) return 1;
				// Sharp isolated pillar at cell (0, -3) -> top-right corner at (6.0, -12.0)
				if (x == 0 && (y == -4 || y == -3)) return 1;
				return 0;
			});
			// Corner (6.0,-12.0) strikes bottom edge at rel_x = -0.75 (midpoint between -r and 0)
			w.PlayerPod().ResetPose(Vec3d(6.75, -6.0, 0.0), Vec3d(0.0, -4.0, 0.0), 0.12, 0.0);
		},
		[](double /*t*/, const World&) { return PodControlInput{}; },
		[](const World& w, const ScenarioMetrics& m, std::string& out) {
			const auto& p = w.PlayerPod().Body().position;
			const bool ok = m.all_finite && (m.pod_impacts >= 1 || m.peak_abs_theta > 0.2) && (p.x > 6.5);
			std::ostringstream oss;
			oss << "end_pos=(" << p.x << "," << p.y << ") peak_|theta|=" << m.peak_abs_theta
			    << " impacts=" << m.pod_impacts;
			out = oss.str();
			return ok;
		}
	};
}

} // namespace scenarios
} // namespace dg4
