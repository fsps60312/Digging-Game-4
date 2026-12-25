#include "tools/physics_visualizer/scenarios/cases/scenario_cases.hpp"

#include <sstream>

namespace dg4 {
namespace scenarios {

PhysicsScenario MakeParticleChamberScenario() {
	return PhysicsScenario{
		0, "particle-chamber", "Particles",
		"3D Particle Chamber Stress",
		"Sustained digging inside a narrow canyon generating peak genuine 3D Gravel cubes & 3D Fume tetrahedra.",
		6.5, 808,
		[](World& w) {
			w.Terrain().SetGenerator([](int32_t x, int32_t y) -> uint16_t {
				if (y <= -5) return 1;
				if (x <= -3 || x >= 4) return 1;
				return 0;
			});
			w.PlayerPod().ResetPose(Vec3d(3.0, -21.0, 0.0), Vec3d(0.0), 0.0, 0.0);
		},
		[](double t, const World&) {
			PodControlInput c;
			if (t >= 0.8 && t < 5.0) c.brake = true;
			else if (t >= 5.0) c.thrust = true;
			return c;
		},
		[](const World& w, const ScenarioMetrics& m, std::string& out) {
			const bool ok = m.all_finite && m.blocks_destroyed >= 3 && m.max_gravels >= 40 && m.max_fumes >= 150;
			std::ostringstream oss;
			oss << "dug=" << m.blocks_destroyed << " max_gravel3d=" << m.max_gravels
			    << " max_fume3d=" << m.max_fumes << " end_y=" << w.PlayerPod().Body().position.y;
			out = oss.str();
			return ok;
		}
	};
}

} // namespace scenarios
} // namespace dg4
