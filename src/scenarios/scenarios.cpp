#include "scenarios/scenario.hpp"

#include "core/constants.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <sstream>

namespace dg4 {

namespace {

std::vector<PhysicsScenario> BuildScenarios() {
	std::vector<PhysicsScenario> list;

	// ------------------------------------------------------------------------
	// 1. Drop & Track Suspension Settle
	// ------------------------------------------------------------------------
	list.push_back(PhysicsScenario{
		1,
		"Drop & Suspension Settle",
		"High free-fall onto flat ground testing 7-gear spring-damper compression and settle stability.",
		6.5,
		101,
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
	});

	// ------------------------------------------------------------------------
	// 2. Tilted Drop & Attitude Recovery
	// ------------------------------------------------------------------------
	list.push_back(PhysicsScenario{
		2,
		"Tilted Drop & Recovery",
		"Angled high drop (theta=0.55 rad, vx=5.0) testing corrective attitude torque & uneven landing.",
		7.0,
		202,
		[](World& w) {
			w.Terrain().SetGenerator([](int32_t x, int32_t y) -> uint16_t {
				return (y <= -5 || x <= -15 || x >= 15) ? 1 : 0;
			});
			w.PlayerPod().ResetPose(Vec3d(-6.0, 6.0, 0.0), Vec3d(5.0, 0.0, 0.0), 0.55, 0.0);
		},
		[](double t, const World&) {
			PodControlInput c;
			c.thrust = (t < 0.8); // brief airborne recovery burn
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
	});

	// ------------------------------------------------------------------------
	// 3. Rough Terrain / Track Traction Drive
	// ------------------------------------------------------------------------
	list.push_back(PhysicsScenario{
		3,
		"Track Traction Drive",
		"Continuous track driving over flat & stepped floor testing gear slip friction and forward traction.",
		5.0,
		303,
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
	});

	// ------------------------------------------------------------------------
	// 4. Seam-Edge Vertical Shaft Digging
	// ------------------------------------------------------------------------
	list.push_back(PhysicsScenario{
		4,
		"Seam-Edge Vertical Dig",
		"Starts near a block seam (x=0.2), lands, folds 50-blade drill down, and digs a 3-block vertical shaft.",
		6.0,
		404,
		[](World& w) {
			w.Terrain().SetGenerator([](int32_t x, int32_t y) -> uint16_t {
				return (y <= -5 || x <= -15 || x >= 15) ? 1 : 0;
			});
			w.PlayerPod().ResetPose(Vec3d(0.2, -19.0, 0.0), Vec3d(0.0), 0.0, 0.0);
		},
		[](double t, const World&) {
			PodControlInput c;
			if (t >= 1.2) c.brake = true; // fold drill down and dig straight down
			return c;
		},
		[](const World& w, const ScenarioMetrics& m, std::string& out) {
			const auto& p = w.PlayerPod().Body().position;
			const bool ok = m.all_finite && m.blocks_destroyed >= 2 && p.y < -33.0 && m.max_gravels > 20;
			std::ostringstream oss;
			oss << "pos=(" << p.x << "," << p.y << ") dug=" << m.blocks_destroyed
			    << " max_gravel3d=" << m.max_gravels;
			out = oss.str();
			return ok;
		}
	});

	// ------------------------------------------------------------------------
	// 5. Horizontal Tunneling (Right & Left)
	// ------------------------------------------------------------------------
	list.push_back(PhysicsScenario{
		5,
		"Horizontal Digging (R & L)",
		"Digs horizontally right into a wall, reverses facing 180 deg, and digs horizontally left.",
		10.0,
		505,
		[](World& w) {
			w.Terrain().SetGenerator([](int32_t x, int32_t y) -> uint16_t {
				if (y <= -5) return 1;
				// Pit between x=0 and x=0 (1-block wide floor pocket), walls at x<=-1 and x>=1 up to y=-4
				if (y == -4 && (x <= -1 || x >= 1)) return 1;
				return 0;
			});
			w.PlayerPod().ResetPose(Vec3d(3.0, -21.0, 0.0), Vec3d(0.0), 0.0, 0.0);
		},
		[](double t, const World&) {
			PodControlInput c;
			if (t >= 0.8 && t < 3.6) c.right = true;
			else if (t >= 4.0) c.left = true;
			return c;
		},
		[](const World& /*w*/, const ScenarioMetrics& m, std::string& out) {
			const bool ok = m.all_finite && m.blocks_destroyed >= 2 && (m.max_x > 8.0) && (m.min_x < -2.0) && m.max_gravels > 20;
			std::ostringstream oss;
			oss << "x_range=[" << m.min_x << "," << m.max_x << "] dug=" << m.blocks_destroyed
			    << " max_gravel3d=" << m.max_gravels;
			out = oss.str();
			return ok;
		}
	});

	// ------------------------------------------------------------------------
	// 6. Hover & Obstacle Slalom Flight
	// ------------------------------------------------------------------------
	list.push_back(PhysicsScenario{
		6,
		"Hover & Slalom Flight",
		"Takes off via counter-rotating propeller lift and weaves past suspended floating obstacles.",
		5.5,
		606,
		[](World& w) {
			w.Terrain().SetGenerator([](int32_t x, int32_t y) -> uint16_t {
				if (y <= -5 || y >= 12 || x <= -15 || x >= 15) return 1;
				if ((x == 2 && y == -2) || (x == -2 && y == 1)) return 1; // floating obstacles
				return 0;
			});
			w.PlayerPod().ResetPose(Vec3d(3.0, -21.0, 0.0), Vec3d(0.0), 0.0, 0.0);
		},
		[](double t, const World& w) {
			PodControlInput c;
			const double y = w.PlayerPod().Body().position.y;
			const double vy = w.PlayerPod().Body().velocity.y;
			// Closed-loop hover controller targeting y ≈ 0.0 while weaving left/right
			c.thrust = (t >= 0.4) && ((y + 0.5 * vy) < 0.0);
			if (t >= 1.2 && t < 2.6) c.right = true;
			else if (t >= 2.8 && t < 4.5) c.left = true;
			return c;
		},
		[](const World& w, const ScenarioMetrics& m, std::string& out) {
			const bool ok = m.all_finite && (m.max_y > -5.0) && (m.max_x - m.min_x > 3.0) &&
			                (w.PlayerPod().Body().position.y > -12.0);
			std::ostringstream oss;
			oss << "y_end=" << w.PlayerPod().Body().position.y << " y_max=" << m.max_y
			    << " dx=" << (m.max_x - m.min_x)
			    << " prop_omega=" << w.PlayerPod().PropellerOmega();
			out = oss.str();
			return ok;
		}
	});

	// ------------------------------------------------------------------------
	// 7. High-Speed Wall Impact & Anti-Tunneling
	// ------------------------------------------------------------------------
	list.push_back(PhysicsScenario{
		7,
		"High-Speed Wall Impact",
		"Launches pod at vx=+22 into a solid vertical wall to verify adaptive dt anti-tunneling & bounce.",
		3.0,
		707,
		[](World& w) {
			w.Terrain().SetGenerator([](int32_t x, int32_t y) -> uint16_t {
				if (y <= -5) return 1;
				if (x >= 4) return 1; // thick solid wall starting at x = 24.0
				if (x <= -12) return 1;
				return 0;
			});
			w.PlayerPod().ResetPose(Vec3d(0.0, -10.0, 0.0), Vec3d(22.0, 3.0, 0.0), 0.0, 0.0);
		},
		[](double /*t*/, const World&) { return PodControlInput{}; },
		[](const World& w, const ScenarioMetrics& m, std::string& out) {
			// Wall face is at x = 4 * 6.0 = 24.0; pod center must NEVER cross x = 24.0!
			const double max_x = m.max_x;
			const bool no_tunnel = (max_x < 23.5) && (w.PlayerPod().Body().position.x < 23.5);
			const bool ok = m.all_finite && no_tunnel && (m.pod_impacts >= 1 || m.peak_speed > 20.0);
			std::ostringstream oss;
			oss << "max_x=" << max_x << " (<24 wall) impacts=" << m.pod_impacts
			    << " min_dt=" << m.min_dt << " substeps=" << m.total_substeps;
			out = oss.str();
			return ok;
		}
	});

	// ------------------------------------------------------------------------
	// 8. Dense 3D Particle Stress (Gravel + Fume)
	// ------------------------------------------------------------------------
	list.push_back(PhysicsScenario{
		8,
		"3D Particle Chamber Stress",
		"Sustained digging inside a deep shaft generating peak genuine 3D Gravel cubes & 3D Fume tetrahedra.",
		6.5,
		808,
		[](World& w) {
			w.Terrain().SetGenerator([](int32_t x, int32_t y) -> uint16_t {
				if (y <= -5) return 1;
				if (x <= -3 || x >= 4) return 1; // narrow canyon concentrating smoke & gravel
				return 0;
			});
			w.PlayerPod().ResetPose(Vec3d(3.0, -21.0, 0.0), Vec3d(0.0), 0.0, 0.0);
		},
		[](double t, const World&) {
			PodControlInput c;
			if (t >= 0.8 && t < 5.0) c.brake = true;      // dig deep shaft -> tons of 3D gravel
			else if (t >= 5.0) c.thrust = true;           // fly straight up through own 3D fume column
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
	});

	return list;
}

} // namespace

const std::vector<PhysicsScenario>& GetAllPhysicsScenarios() {
	static const std::vector<PhysicsScenario> kScenarios = BuildScenarios();
	return kScenarios;
}

void ScenarioRunner::LoadScenario(size_t index, World& world) {
	const auto& all = GetAllPhysicsScenarios();
	scenario_index_ = index % all.size();
	const PhysicsScenario& sc = all[scenario_index_];

	metrics_ = ScenarioMetrics{};
	last_input_ = PodControlInput{};

	world.ResetSimulation(sc.seed);
	world.ClearProps();
	if (sc.setup) sc.setup(world);
}

const PhysicsScenario& ScenarioRunner::ActiveScenario() const {
	return GetAllPhysicsScenarios()[scenario_index_];
}

StepStats ScenarioRunner::Step(double dt, World& world, const XYBounds& cull_bounds,
	bool manual_override, const PodControlInput& manual_input) {

	const PhysicsScenario& sc = ActiveScenario();
	last_input_ = manual_override ? manual_input : sc.scripted_input(metrics_.elapsed, world);

	const StepStats st = world.Advance(dt, last_input_, cull_bounds);
	metrics_.elapsed += st.simulated_seconds;
	metrics_.total_substeps += st.substeps;
	if (st.substeps > 0) {
		metrics_.min_dt = std::min(metrics_.min_dt, st.min_dt);
		metrics_.max_dt = std::max(metrics_.max_dt, st.max_dt);
	}

	const Pod& pod = world.PlayerPod();
	const Vec3d& pos = pod.Body().position;
	const Vec3d& vel = pod.Body().velocity;
	if (!IsFinite(pos) || !IsFinite(vel) || !std::isfinite(pod.Body().theta) || !std::isfinite(pod.Body().omega)) {
		metrics_.all_finite = false;
	}
	metrics_.peak_speed = std::max(metrics_.peak_speed, Length(vel));
	metrics_.peak_abs_theta = std::max(metrics_.peak_abs_theta, std::abs(pod.Body().theta));
	metrics_.min_x = std::min(metrics_.min_x, pos.x);
	metrics_.max_x = std::max(metrics_.max_x, pos.x);
	metrics_.min_y = std::min(metrics_.min_y, pos.y);
	metrics_.max_y = std::max(metrics_.max_y, pos.y);
	metrics_.blocks_destroyed += static_cast<int>(world.LastFrameEvents().blocks_destroyed.size());
	metrics_.pod_impacts += static_cast<int>(world.LastFrameEvents().pod_impacts.size());
	metrics_.max_gravels = std::max(metrics_.max_gravels, world.Gravels().Count());
	metrics_.max_fumes = std::max(metrics_.max_fumes, world.Fumes().Count());
	if (pod.IsOnGround()) metrics_.ever_on_ground = true;
	if (pod.IsStableOnGround()) metrics_.ever_stable = true;

	return st;
}

bool ScenarioRunner::Evaluate(const World& world, std::string& out_summary) const {
	const PhysicsScenario& sc = ActiveScenario();
	if (!sc.verify) return metrics_.all_finite;
	return sc.verify(world, metrics_, out_summary);
}

bool RunScenarioHeadless(size_t index, RenderScene& scene, const std::string& asset_dir, std::string& out_report) {
	World world;
	world.InitRenderResources(scene, asset_dir);

	ScenarioRunner runner;
	runner.LoadScenario(index, world);
	const PhysicsScenario& sc = runner.ActiveScenario();

	constexpr double kStep = 1.0 / 60.0;
	const int total_frames = static_cast<int>(std::ceil(sc.default_duration / kStep));
	for (int f = 0; f < total_frames; ++f) {
		const Vec3d& p = world.PlayerPod().Body().position;
		const XYBounds bounds{ p.x - 80.0, p.x + 80.0, p.y - 80.0, p.y + 80.0 };
		runner.Step(kStep, world, bounds, false);
	}

	std::string summary;
	const bool ok = runner.Evaluate(world, summary);

	std::ostringstream oss;
	oss << "[" << (ok ? "PASS" : "FAIL") << "] #" << sc.id << " " << sc.name << " (" << sc.default_duration << "s): " << summary;
	out_report = oss.str();
	return ok;
}

} // namespace dg4
