#include "tools/physics_visualizer/scenarios/cases/scenario_cases.hpp"

#include <sstream>

namespace dg4 {
namespace scenarios {

PhysicsScenario MakeUpwardCornerWedgeScenario() {
	return PhysicsScenario{
		0, "upward-corner-wedge", "Collision",
		"Upward + Horizontal Overhang",
		"Launches pod at (vx=+50, vy=+60) into an exposed overhead ceiling corner (overhang at x>=1, y>=1).",
		4.0, 1717,
		[](World& w) {
			w.Terrain().SetGenerator([](int32_t x, int32_t y) -> uint16_t {
				if (y <= -5 || y >= 8 || x <= -12 || x >= 12) return 1;
				// Overhead protruding ledge: bottom-left exposed corner sits at (6.0, 6.0)
				if (x >= 1 && y >= 1 && y <= 3) return 1;
				return 0;
			});
			// Aimed straight up-right to strike the exposed overhead corner (6.0, 6.0)
			w.PlayerPod().ResetPose(Vec3d(-9.0, -12.0, 0.0), Vec3d(50.0, 60.0, 0.0), 0.2, -1.5);
		},
		[](double /*t*/, const World&) { return PodControlInput{}; },
		[](const World& w, const ScenarioMetrics& m, std::string& out) {
			const auto& p = w.PlayerPod().Body().position;
			// Must stay outside overhang [6,72]x[6,24] and floor y=-24
			const bool in_overhang = (p.x > 6.5 && p.y > 6.5 && p.y < 23.5);
			const bool ok = m.all_finite && !in_overhang && (m.min_y > -23.5) &&
			                m.pod_impacts >= 1 && m.min_dt < 6e-4;
			std::ostringstream oss;
			oss << "peak_v=" << m.peak_speed << " max=(" << m.max_x << "," << m.max_y << ")"
			    << " end=(" << p.x << "," << p.y << ") peak_|theta|=" << m.peak_abs_theta
			    << " impacts=" << m.pod_impacts << " min_dt=" << m.min_dt;
			out = oss.str();
			return ok;
		}
	};
}

} // namespace scenarios
} // namespace dg4
