#include "tools/physics_visualizer/scenarios/cases/scenario_cases.hpp"

#include <sstream>

namespace dg4 {
namespace scenarios {

PhysicsScenario MakeDiagonalCeilingImpactScenario() {
	return PhysicsScenario{
		0, "diagonal-ceiling-impact", "Collision",
		"High-Speed Horizontal + Upward",
		"Launches pod diagonally up-right at (vx=+75, vy=+75) into a ceiling + right wall corner.",
		3.5, 1616,
		[](World& w) {
			w.Terrain().SetGenerator([](int32_t x, int32_t y) -> uint16_t {
				// Enclosed box: floor y<=-5 (-24), ceiling y>=4 (+24), left x<=-10 (-54), right x>=5 (+30)
				if (y <= -5 || y >= 4 || x <= -10 || x >= 5) return 1;
				return 0;
			});
			w.PlayerPod().ResetPose(Vec3d(-12.0, -12.0, 0.0), Vec3d(75.0, 75.0, 0.0), -0.25, 0.5);
		},
		[](double /*t*/, const World&) { return PodControlInput{}; },
		[](const World& w, const ScenarioMetrics& m, std::string& out) {
			const auto& p = w.PlayerPod().Body().position;
			// Ceiling bottom is y = +24.0; right wall left face is x = +30.0
			const bool no_tunnel = (m.max_y < 23.5) && (m.max_x < 29.5) && (m.min_y > -23.5);
			const bool bounced_back = (p.x < m.max_x - 2.0) && (p.y < m.max_y - 2.0);
			const bool ok = m.all_finite && no_tunnel && bounced_back && m.pod_impacts >= 2 && m.min_dt < 5e-4;
			std::ostringstream oss;
			oss << "peak_v=" << m.peak_speed << " max=(" << m.max_x << "," << m.max_y << ") (<30,<24)"
			    << " end=(" << p.x << "," << p.y << ") impacts=" << m.pod_impacts << " min_dt=" << m.min_dt;
			out = oss.str();
			return ok;
		}
	};
}

} // namespace scenarios
} // namespace dg4
