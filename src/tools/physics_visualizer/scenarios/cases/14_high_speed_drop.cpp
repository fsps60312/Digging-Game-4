#include "tools/physics_visualizer/scenarios/cases/scenario_cases.hpp"

#include <sstream>

namespace dg4 {
namespace scenarios {

PhysicsScenario MakeHighSpeedDropScenario() {
	return PhysicsScenario{
		0, "high-speed-drop", "Collision",
		"High-Speed Vertical Drop",
		"Launches pod straight down at vy=-120 onto flat ground to stress-test vertical anti-tunneling & rebound.",
		3.5, 1414,
		[](World& w) {
			w.Terrain().SetGenerator([](int32_t x, int32_t y) -> uint16_t {
				if (y <= -5 || y >= 20) return 1;
				if (x <= -15 || x >= 15) return 1;
				return 0;
			});
			// Floor surface is at y = -24.0; drop from y = +12.0 at vy = -120
			w.PlayerPod().ResetPose(Vec3d(3.0, 12.0, 0.0), Vec3d(0.0, -120.0, 0.0), 0.0, 0.0);
		},
		[](double /*t*/, const World&) { return PodControlInput{}; },
		[](const World& w, const ScenarioMetrics& m, std::string& out) {
			const auto& p = w.PlayerPod().Body().position;
			// Floor top is y = -24.0; body radius = 1.5 -> must never tunnel below y = -23.5
			const bool no_tunnel = (m.min_y > -23.5) && (p.y > -24.0);
			const bool ok = m.all_finite && no_tunnel && m.pod_impacts >= 1 && m.min_dt < 5e-4;
			std::ostringstream oss;
			oss << "peak_v=" << m.peak_speed << " min_y=" << m.min_y << " (>-24 floor) end_y=" << p.y
			    << " impacts=" << m.pod_impacts << " min_dt=" << m.min_dt << " substeps=" << m.total_substeps;
			out = oss.str();
			return ok;
		}
	};
}

} // namespace scenarios
} // namespace dg4
