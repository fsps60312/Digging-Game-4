#include "tools/physics_visualizer/scenarios/cases/scenario_cases.hpp"

#include <sstream>

namespace dg4 {
namespace scenarios {

PhysicsScenario MakeHighSpeedCornerDropScenario() {
	return PhysicsScenario{
		0, "high-speed-corner-drop", "Collision",
		"High-Speed Drop on Corner",
		"Launches pod downward at vy=-90 directly onto an exposed pillar corner aimed at its bottom OBB edge.",
		4.0, 1515,
		[](World& w) {
			w.Terrain().SetGenerator([](int32_t x, int32_t y) -> uint16_t {
				if (y <= -5 || y >= 20) return 1;
				if (x <= -15 || x >= 15) return 1;
				// Isolated sharp pillar at x=0, y=-4..-3 -> exposed top-right corner at (6.0, -12.0)
				if (x == 0 && (y == -4 || y == -3)) return 1;
				return 0;
			});
			// Center at x=6.75 -> corner (6.0,-12.0) hits interior of pod's bottom edge at high speed
			w.PlayerPod().ResetPose(Vec3d(6.75, 10.0, 0.0), Vec3d(0.0, -90.0, 0.0), 0.15, 0.0);
		},
		[](double /*t*/, const World&) { return PodControlInput{}; },
		[](const World& w, const ScenarioMetrics& m, std::string& out) {
			const auto& p = w.PlayerPod().Body().position;
			// Must stay outside pillar [0,6]x[-24,-12] and floor y=-24, and deflect strongly off the corner
			const bool in_pillar = (p.x > 0.5 && p.x < 5.5 && p.y < -12.5 && p.y > -23.5);
			const bool ok = m.all_finite && !in_pillar && (m.min_y > -23.5) &&
			                m.pod_impacts >= 1 && m.peak_abs_theta > 0.3 && m.min_dt < 5e-4;
			std::ostringstream oss;
			oss << "peak_v=" << m.peak_speed << " end=(" << p.x << "," << p.y << ") peak_|theta|=" << m.peak_abs_theta
			    << " impacts=" << m.pod_impacts << " min_dt=" << m.min_dt;
			out = oss.str();
			return ok;
		}
	};
}

} // namespace scenarios
} // namespace dg4
