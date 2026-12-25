#include "tools/physics_visualizer/scenarios/cases/scenario_cases.hpp"

#include <cmath>
#include <sstream>

namespace dg4 {
namespace scenarios {

PhysicsScenario MakeTrackDriveScenario() {
	return PhysicsScenario{
		0, "track-drive", "Tracks",
		"Track Traction Drive",
		"Continuous track driving over flat floor testing gear slip friction, forward traction, and braking.",
		5.0, 303,
		[](World& w) {
			w.Terrain().SetGenerator([](int32_t x, int32_t y) -> uint16_t {
				if (y <= -5) return 1;
				if (x <= -12 || x >= 15) return 1;
				return 0;
			});
			w.PlayerPod().ResetPose(Vec3d(-24.0, -20.0, 0.0), Vec3d(0.0), 0.0, 0.0);
		},
		[](double t, const World&) {
			PodControlInput c;
			if (t >= 0.6 && t < 3.6) c.right = true;
			else if (t >= 3.6) c.brake = true;
			return c;
		},
		[](const World& w, const ScenarioMetrics& m, std::string& out) {
			const double x = w.PlayerPod().Body().position.x;
			const double vx = std::abs(w.PlayerPod().Body().velocity.x);
			const bool ok = m.all_finite && (x > -5.0) && m.ever_on_ground && vx < 4.0;
			std::ostringstream oss;
			oss << "x=-24->" << x << " peak_v=" << m.peak_speed << " end_|vx|=" << vx;
			out = oss.str();
			return ok;
		}
	};
}

} // namespace scenarios
} // namespace dg4
