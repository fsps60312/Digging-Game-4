#include "scenarios/scenario.hpp"

#include "core/constants.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <sstream>

namespace dg4 {

namespace {

std::string ToLower(std::string s) {
	for (char& c : s) {
		c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
	}
	return s;
}

std::vector<PhysicsScenario> BuildScenarios() {
	std::vector<PhysicsScenario> list;
	auto add = [&](PhysicsScenario sc) {
		sc.id = static_cast<int>(list.size()) + 1;
		list.push_back(std::move(sc));
	};

	// ------------------------------------------------------------------------
	// Drop & Track Suspension Settle
	// ------------------------------------------------------------------------
	add(PhysicsScenario{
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
	});

	// ------------------------------------------------------------------------
	// Tilted Drop & Attitude Recovery
	// ------------------------------------------------------------------------
	add(PhysicsScenario{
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
	});

	// ------------------------------------------------------------------------
	// Track Traction Drive
	// ------------------------------------------------------------------------
	add(PhysicsScenario{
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
	});

	// ------------------------------------------------------------------------
	// Seam-Edge Vertical Shaft Digging
	// ------------------------------------------------------------------------
	add(PhysicsScenario{
		0, "seam-dig", "Digging",
		"Seam-Edge Vertical Dig",
		"Starts near a block seam (x=0.2), lands, folds 50-blade drill down, and digs a vertical shaft.",
		6.0, 404,
		[](World& w) {
			w.Terrain().SetGenerator([](int32_t x, int32_t y) -> uint16_t {
				return (y <= -5 || x <= -15 || x >= 15) ? 1 : 0;
			});
			w.PlayerPod().ResetPose(Vec3d(0.2, -19.0, 0.0), Vec3d(0.0), 0.0, 0.0);
		},
		[](double t, const World&) {
			PodControlInput c;
			if (t >= 1.2) c.brake = true;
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
	// Horizontal Tunneling (Right & Left)
	// ------------------------------------------------------------------------
	add(PhysicsScenario{
		0, "horizontal-dig", "Digging",
		"Horizontal Digging (R & L)",
		"Digs horizontally right into a wall, reverses facing 180 deg, and digs horizontally left.",
		10.0, 505,
		[](World& w) {
			w.Terrain().SetGenerator([](int32_t x, int32_t y) -> uint16_t {
				if (y <= -5) return 1;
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
	// Hover & Obstacle Slalom Flight
	// ------------------------------------------------------------------------
	add(PhysicsScenario{
		0, "hover-slalom", "Flight",
		"Hover & Slalom Flight",
		"Takes off via counter-rotating propeller lift and weaves past suspended floating obstacles.",
		5.5, 606,
		[](World& w) {
			w.Terrain().SetGenerator([](int32_t x, int32_t y) -> uint16_t {
				if (y <= -5 || y >= 12 || x <= -15 || x >= 15) return 1;
				if ((x == 2 && y == -2) || (x == -2 && y == 1)) return 1;
				return 0;
			});
			w.PlayerPod().ResetPose(Vec3d(3.0, -21.0, 0.0), Vec3d(0.0), 0.0, 0.0);
		},
		[](double t, const World& w) {
			PodControlInput c;
			const double y = w.PlayerPod().Body().position.y;
			const double vy = w.PlayerPod().Body().velocity.y;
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
	// High-Speed Wall Impact & Anti-Tunneling
	// ------------------------------------------------------------------------
	add(PhysicsScenario{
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
	});

	// ------------------------------------------------------------------------
	// Dense 3D Particle Stress (Gravel + Fume)
	// ------------------------------------------------------------------------
	add(PhysicsScenario{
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
	});

	// ------------------------------------------------------------------------
	// 9. Block Corner vs. Pod OBB Edge Interior
	// ------------------------------------------------------------------------
	add(PhysicsScenario{
		0, "corner-edge-poke", "Collision",
		"Block Corner vs OBB Edge",
		"Drops pod onto a single block corner aimed at the interior of its bottom edge (between old sample pts).",
		4.5, 909,
		[](World& w) {
			w.Terrain().SetGenerator([](int32_t x, int32_t y) -> uint16_t {
				if (y <= -5 || x <= -15 || x >= 15) return 1;
				// Sharp isolated pillar at cell (0, -3) -> top-right corner at (6.0, -12.0)
				if (x == 0 && (y == -4 || y == -3)) return 1;
				return 0;
			});
			// Pod center at x=6.75 -> corner (6.0,-12.0) strikes bottom edge at rel_x = -0.75 (exact midpoint between -r and 0!)
			w.PlayerPod().ResetPose(Vec3d(6.75, -6.0, 0.0), Vec3d(0.0, -4.0, 0.0), 0.12, 0.0);
		},
		[](double /*t*/, const World&) { return PodControlInput{}; },
		[](const World& w, const ScenarioMetrics& m, std::string& out) {
			const auto& p = w.PlayerPod().Body().position;
			// Pod should deflect off the corner cleanly to the right without tunneling into the pillar
			const bool ok = m.all_finite && (m.pod_impacts >= 1 || m.peak_abs_theta > 0.2) && (p.x > 6.5);
			std::ostringstream oss;
			oss << "end_pos=(" << p.x << "," << p.y << ") peak_|theta|=" << m.peak_abs_theta
			    << " impacts=" << m.pod_impacts;
			out = oss.str();
			return ok;
		}
	});

	// ------------------------------------------------------------------------
	// 10. Circular Gear Diagonal Corner Contact
	// ------------------------------------------------------------------------
	add(PhysicsScenario{
		0, "gear-corner-step", "Tracks",
		"Gear Diagonal Corner Drive",
		"Drives pod across a jagged stepped gap so circular track gears strike block corners at ~45 deg diagonals.",
		5.5, 1010,
		[](World& w) {
			w.Terrain().SetGenerator([](int32_t x, int32_t y) -> uint16_t {
				if (y <= -6) return 1;
				if (x <= -12 || x >= 15) return 1;
				// Floor at y=-5 with a 1-block pit at x=0 and a raised step at x>=3
				if (y == -5 && x != 0) return 1;
				return 0;
			});
			w.PlayerPod().ResetPose(Vec3d(-12.0, -21.0, 0.0), Vec3d(0.0), 0.0, 0.0);
		},
		[](double t, const World&) {
			PodControlInput c;
			if (t >= 0.5 && t < 4.5) c.right = true;
			return c;
		},
		[](const World& w, const ScenarioMetrics& m, std::string& out) {
			const auto& p = w.PlayerPod().Body().position;
			const bool ok = m.all_finite && m.ever_on_ground && (m.max_x > 2.0) && (p.y > -30.0);
			std::ostringstream oss;
			oss << "x=-12->" << p.x << " max_x=" << m.max_x << " y=" << p.y
			    << " peak_|theta|=" << m.peak_abs_theta;
			out = oss.str();
			return ok;
		}
	});

	// ------------------------------------------------------------------------
	// 11. Spinning OBB Ricochet in Narrow Stepped Pit
	// ------------------------------------------------------------------------
	add(PhysicsScenario{
		0, "spinning-ricochet", "Collision",
		"Spinning OBB Ricochet",
		"Launches a fast-spinning pod (omega=4.5, vx=11) into a stepped chamber testing full-perimeter OBB impulses.",
		4.5, 1111,
		[](World& w) {
			w.Terrain().SetGenerator([](int32_t x, int32_t y) -> uint16_t {
				if (y <= -5 || y >= 4) return 1;
				if (x <= -3 || x >= 4) return 1;
				if (x == 3 && y == -4) return 1; // stepped corner ledge inside chamber
				return 0;
			});
			w.PlayerPod().ResetPose(Vec3d(-6.0, -2.0, 0.0), Vec3d(11.0, 4.0, 0.0), 0.4, 4.5);
		},
		[](double /*t*/, const World&) { return PodControlInput{}; },
		[](const World& w, const ScenarioMetrics& m, std::string& out) {
			const auto& p = w.PlayerPod().Body().position;
			// Chamber interior is x in [-12, 24], y in [-24, 24]
			const bool inside = (m.min_x > -12.5) && (m.max_x < 24.5) && (p.y > -25.0) && (m.max_y < 24.5);
			const bool ok = m.all_finite && inside && m.pod_impacts >= 2;
			std::ostringstream oss;
			oss << "x=[" << m.min_x << "," << m.max_x << "] impacts=" << m.pod_impacts
			    << " end=(" << p.x << "," << p.y << ") min_dt=" << m.min_dt;
			out = oss.str();
			return ok;
		}
	});

	// ------------------------------------------------------------------------
	// 12. Incredibly High-Speed Impact (Hypersonic Anti-Tunneling Stress)
	// ------------------------------------------------------------------------
	add(PhysicsScenario{
		0, "hypersonic-impact", "Collision",
		"Incredibly High-Speed Impact",
		"Launches pod at vx=+150 (25 blocks/s) into a solid wall to stress-test adaptive dt & zero tunneling.",
		3.0, 1212,
		[](World& w) {
			w.Terrain().SetGenerator([](int32_t x, int32_t y) -> uint16_t {
				if (y <= -5 || y >= 15) return 1;
				if (x <= -20 || x >= 6) return 1; // Solid wall face at x = 6 * 6.0 = 36.0
				return 0;
			});
			w.PlayerPod().ResetPose(Vec3d(-30.0, -8.0, 0.0), Vec3d(150.0, 5.0, 0.0), 0.2, 0.0);
		},
		[](double /*t*/, const World&) { return PodControlInput{}; },
		[](const World& w, const ScenarioMetrics& m, std::string& out) {
			const auto& p = w.PlayerPod().Body().position;
			// Wall face is at x = 36.0; pod body radius is 1.5 -> must NEVER tunnel past x = 35.5
			const bool no_tunnel = (m.max_x < 35.5) && (m.min_x > -120.5) && (p.y > -25.0);
			const bool bounced = (p.x < m.max_x - 3.0);
			const bool ok = m.all_finite && no_tunnel && bounced && m.pod_impacts >= 1 && m.min_dt < 5e-4;
			std::ostringstream oss;
			oss << "peak_v=" << m.peak_speed << " max_x=" << m.max_x << " (<36 wall) end_x=" << p.x
			    << " impacts=" << m.pod_impacts << " min_dt=" << m.min_dt << " substeps=" << m.total_substeps;
			out = oss.str();
			return ok;
		}
	});

	// ------------------------------------------------------------------------
	// 13. High-Speed 1-Block Hole Crossing
	// ------------------------------------------------------------------------
	add(PhysicsScenario{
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
			// Start on left runway moving fast rightward toward the 1-block hole [0, 6]
			w.PlayerPod().ResetPose(Vec3d(-24.0, -22.05, 0.0), Vec3d(35.0, 0.0, 0.0), 0.0, 0.0);
		},
		[](double t, const World&) {
			PodControlInput c;
			c.right = (t < 2.2);
			return c;
		},
		[](const World& w, const ScenarioMetrics& m, std::string& out) {
			const auto& p = w.PlayerPod().Body().position;
			// Must clear the 1-block hole [0, 6] completely and keep rolling on the right runway (y >= -24.0)
			const bool cleared_gap = (p.x > 18.0) && (m.min_y > -24.0) && (p.y > -24.0);
			const bool ok = m.all_finite && cleared_gap && m.ever_on_ground;
			std::ostringstream oss;
			oss << "x=-24->" << p.x << " min_y=" << m.min_y << " end_y=" << p.y
			    << " peak_v=" << m.peak_speed << " ground=" << w.PlayerPod().IsOnGround();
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

std::optional<size_t> FindScenarioIndex(const std::string& id_or_slug) {
	if (id_or_slug.empty()) return std::nullopt;
	const auto& all = GetAllPhysicsScenarios();

	// 1. Try 1-based integer ID
	char* endptr = nullptr;
	const long num = std::strtol(id_or_slug.c_str(), &endptr, 10);
	if (endptr && *endptr == '\0') {
		if (num >= 1 && static_cast<size_t>(num) <= all.size()) {
			return static_cast<size_t>(num - 1);
		}
		return std::nullopt;
	}

	// 2. Match slug (case-insensitive)
	const std::string needle = ToLower(id_or_slug);
	for (size_t i = 0; i < all.size(); ++i) {
		if (ToLower(all[i].slug) == needle) return i;
	}
	return std::nullopt;
}

std::vector<size_t> FilterScenariosByCategory(const std::string& category) {
	const auto& all = GetAllPhysicsScenarios();
	std::vector<size_t> out;
	const std::string needle = ToLower(category);
	for (size_t i = 0; i < all.size(); ++i) {
		if (needle.empty() || ToLower(all[i].category) == needle) {
			out.push_back(i);
		}
	}
	return out;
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
	oss << "[" << (ok ? "PASS" : "FAIL") << "] #" << sc.id << " [" << sc.category << "] "
	    << sc.name << " (" << sc.slug << ", " << sc.default_duration << "s): " << summary;
	out_report = oss.str();
	return ok;
}

} // namespace dg4
