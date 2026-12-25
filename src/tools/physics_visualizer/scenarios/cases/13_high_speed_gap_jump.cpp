#include "tools/physics_visualizer/scenarios/cases/scenario_cases.hpp"

#include <sstream>

namespace dg4 {
namespace scenarios {

PhysicsScenario MakeHighSpeedGapJumpScenario() {
	return PhysicsScenario{
		0, "high-speed-gap-jump", "Tracks",
		"High-Speed 1-Block Gap Run",
		"Pod rockets across flat ground at vx=+35 right over a 1-block wide chasm onto the far side.",
		3.5, 1313,
		[](World& w) {
			w.Terrain().SetGenerator([](int32_t x, int32_t y) -> uint16_t {
				if (y <= -10 || x <= -15 || x >= 20) return 1;
				// Flat runway at y = -5..-9 with a deep 1-block wide hole at x == 0 (world x in [0, 6])
				if (y <= -5 && x != 0) return 1;
				return 0;
			});
			w.PlayerPod().ResetPose(Vec3d(-24.0, -22.05, 0.0), Vec3d(35.0, 0.0, 0.0), 0.0, 0.0);
		},
		[](double t, const World&) {
			PodControlInput c;
			c.right = (t < 2.2);
			return c;
		},
		[](const World& w, const ScenarioMetrics& m, std::string& out) {
			const auto& p = w.PlayerPod().Body().position;
			const bool cleared_gap = (p.x > 18.0) && (m.min_y > -24.0) && (p.y > -24.0);
			const bool ok = m.all_finite && cleared_gap && m.ever_on_ground;
			std::ostringstream oss;
			oss << "x=-24->" << p.x << " min_y=" << m.min_y << " end_y=" << p.y
			    << " peak_v=" << m.peak_speed << " ground=" << w.PlayerPod().IsOnGround();
			out = oss.str();
			return ok;
		}
	};
}

} // namespace scenarios
} // namespace dg4
