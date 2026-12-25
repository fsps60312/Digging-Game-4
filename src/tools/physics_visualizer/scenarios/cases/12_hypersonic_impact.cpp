#include "tools/physics_visualizer/scenarios/cases/scenario_cases.hpp"

#include <sstream>

namespace dg4 {
namespace scenarios {

PhysicsScenario MakeHypersonicImpactScenario() {
	return PhysicsScenario{
		0, "hypersonic-impact", "Collision",
		"Incredibly High-Speed Impact",
		"Launches pod at vx=+150 (25 blocks/s) into a solid wall to stress-test adaptive dt & zero tunneling.",
		3.0, 1212,
		[](World& w) {
			w.Terrain().SetGenerator([](int32_t x, int32_t y) -> uint16_t {
				if (y <= -5 || y >= 15) return 1;
				if (x <= -20 || x >= 6) return 1; // Solid wall face at x = 36.0
				return 0;
			});
			w.PlayerPod().ResetPose(Vec3d(-30.0, -8.0, 0.0), Vec3d(150.0, 5.0, 0.0), 0.2, 0.0);
		},
		[](double /*t*/, const World&) { return PodControlInput{}; },
		[](const World& w, const ScenarioMetrics& m, std::string& out) {
			const auto& p = w.PlayerPod().Body().position;
			const bool no_tunnel = (m.max_x < 35.5) && (m.min_x > -120.5) && (p.y > -25.0);
			const bool bounced = (p.x < m.max_x - 3.0);
			const bool ok = m.all_finite && no_tunnel && bounced && m.pod_impacts >= 1 && m.min_dt < 5e-4;
			std::ostringstream oss;
			oss << "peak_v=" << m.peak_speed << " max_x=" << m.max_x << " (<36 wall) end_x=" << p.x
			    << " impacts=" << m.pod_impacts << " min_dt=" << m.min_dt << " substeps=" << m.total_substeps;
			out = oss.str();
			return ok;
		}
	};
}

} // namespace scenarios
} // namespace dg4
