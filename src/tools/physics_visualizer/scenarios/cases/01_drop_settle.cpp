#include "tools/physics_visualizer/scenarios/cases/scenario_cases.hpp"

#include <sstream>

namespace dg4 {
namespace scenarios {

PhysicsScenario MakeDropSettleScenario() {
	return PhysicsScenario{
		0, "drop-settle", "Suspension",
		"Drop & Suspension Settle",
		"High free-fall onto flat ground testing 7-gear spring-damper compression and settle stability.",
		6.5, 101,
		[](World& w) {
			w.Terrain().SetGenerator([](int32_t x, int32_t y) -> uint16_t {
				return (y <= -5 || x <= -15 || x >= 15) ? 1 : 0;
			});
			w.PlayerPod().ResetPose(Vec3d(3.0, 8.0, 0.0), Vec3d(0.0, 0.0, 0.0), 0.0, 0.0);
		},
		[](double /*t*/, const World&) { return PodControlInput{}; },
		[](const World& w, const ScenarioMetrics& m, std::string& out) {
			const auto& p = w.PlayerPod().Body().position;
			const bool ok = m.all_finite && w.PlayerPod().IsOnGround() && w.PlayerPod().IsStableOnGround() &&
			                p.y > -24.5 && p.y < -20.5 && m.peak_speed > 15.0;
			std::ostringstream oss;
			oss << "y=" << p.y << " peak_v=" << m.peak_speed << " stable=" << w.PlayerPod().IsStableOnGround()
			    << " substeps=" << m.total_substeps;
			out = oss.str();
			return ok;
		}
	};
}

} // namespace scenarios
} // namespace dg4
