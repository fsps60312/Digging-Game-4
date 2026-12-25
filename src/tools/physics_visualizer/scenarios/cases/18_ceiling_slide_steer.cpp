#include "tools/physics_visualizer/scenarios/cases/scenario_cases.hpp"

#include <sstream>

namespace dg4 {
namespace scenarios {

PhysicsScenario MakeCeilingSlideSteerScenario() {
	return PhysicsScenario{
		0, "ceiling-slide-steer", "Flight",
		"Ceiling Pin, Rotate & Steer",
		"Pins the round-roof pod against a flat tiled ceiling under full thrust (W), then tilts & glides left (W+A) and right (W+D).",
		7.5, 1818,
		[](World& w) {
			w.Terrain().SetGenerator([](int32_t /*x*/, int32_t y) -> uint16_t {
				// Flat tiled ceiling at y >= 1 (bottom face at y = +6.0) and floor at y <= -5 (-24.0)
				if (y >= 1 || y <= -5) return 1;
				return 0;
			});
			w.PlayerPod().ResetPose(Vec3d(0.0, 2.0, 0.0), Vec3d(0.0, 4.0, 0.0));
		},
		[](double t, const World&) {
			PodControlInput in;
			in.thrust = true; // Continuously press upward into the ceiling!
			if (t >= 0.8 && t < 2.6) {
				in.left = true;
			} else if (t >= 2.6) {
				in.right = true;
			}
			return in;
		},
		[](const World& w, const ScenarioMetrics& m, std::string& out) {
			const auto& p = w.PlayerPod().Body().position;
			// Ceiling bottom is y = +6.0; round roof radius = 1.5 -> pinned center.y ~= 4.5
			const bool reached_ceiling = (m.max_y > 4.2) && (m.max_y < 5.0);
			const bool rotated_on_ceiling = (m.peak_abs_theta > 0.16);
			const bool steered_left = (m.min_x < -8.0);
			const bool reversed_right = (p.x > m.min_x + 8.0) && (p.y > 2.5);
			const bool ok = m.all_finite && reached_ceiling && rotated_on_ceiling && steered_left && reversed_right;
			std::ostringstream oss;
			oss << "y_max=" << m.max_y << " peak_|theta|=" << m.peak_abs_theta
			    << " x_min=" << m.min_x << " end=(" << p.x << "," << p.y << ")";
			out = oss.str();
			return ok;
		}
	};
}

} // namespace scenarios
} // namespace dg4
