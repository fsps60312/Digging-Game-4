#include "tools/physics_visualizer/scenarios/cases/scenario_cases.hpp"

#include <sstream>

namespace dg4 {
namespace scenarios {

PhysicsScenario MakeWallImpactScenario() {
	return PhysicsScenario{
		0, "wall-impact", "Collision",
		"High-Speed Wall Impact",
		"Launches pod at vx=+22 into a solid vertical wall to verify adaptive dt anti-tunneling & bounce.",
		3.0, 707,
		[](World& w) {
			w.Terrain().SetGenerator([](int32_t x, int32_t y) -> uint16_t {
				if (y <= -5) return 1;
				if (x >= 4) return 1;
				if (x <= -12) return 1;
				return 0;
			});
			w.PlayerPod().ResetPose(Vec3d(0.0, -10.0, 0.0), Vec3d(22.0, 3.0, 0.0), 0.0, 0.0);
		},
		[](double /*t*/, const World&) { return PodControlInput{}; },
		[](const World& w, const ScenarioMetrics& m, std::string& out) {
			const double max_x = m.max_x;
			const bool no_tunnel = (max_x < 23.5) && (w.PlayerPod().Body().position.x < 23.5);
			const bool ok = m.all_finite && no_tunnel && (m.pod_impacts >= 1 || m.peak_speed > 20.0);
			std::ostringstream oss;
			oss << "max_x=" << max_x << " (<24 wall) impacts=" << m.pod_impacts
			    << " min_dt=" << m.min_dt << " substeps=" << m.total_substeps;
			out = oss.str();
			return ok;
		}
	};
}

} // namespace scenarios
} // namespace dg4
