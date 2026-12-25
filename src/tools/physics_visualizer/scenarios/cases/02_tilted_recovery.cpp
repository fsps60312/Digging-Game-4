#include "tools/physics_visualizer/scenarios/cases/scenario_cases.hpp"

#include <cmath>
#include <sstream>

namespace dg4 {
namespace scenarios {

PhysicsScenario MakeTiltedRecoveryScenario() {
	return PhysicsScenario{
		0, "tilted-recovery", "Suspension",
		"Tilted Drop & Recovery",
		"Angled high drop (theta=0.55 rad, vx=5.0) testing corrective attitude torque & uneven landing.",
		7.0, 202,
		[](World& w) {
			w.Terrain().SetGenerator([](int32_t x, int32_t y) -> uint16_t {
				return (y <= -5 || x <= -15 || x >= 15) ? 1 : 0;
			});
			w.PlayerPod().ResetPose(Vec3d(-6.0, 6.0, 0.0), Vec3d(5.0, 0.0, 0.0), 0.55, 0.0);
		},
		[](double t, const World&) {
			PodControlInput c;
			c.thrust = (t < 0.8);
			return c;
		},
		[](const World& w, const ScenarioMetrics& m, std::string& out) {
			const double theta = std::abs(w.PlayerPod().Body().theta);
			const double y = w.PlayerPod().Body().position.y;
			const bool ok = m.all_finite && w.PlayerPod().IsOnGround() && theta < 0.25 && y > -25.0 && y < -20.0;
			std::ostringstream oss;
			oss << "y=" << y << " final_|theta|=" << theta << " peak_|theta|=" << m.peak_abs_theta
			    << " ground=" << w.PlayerPod().IsOnGround();
			out = oss.str();
			return ok;
		}
	};
}

} // namespace scenarios
} // namespace dg4
