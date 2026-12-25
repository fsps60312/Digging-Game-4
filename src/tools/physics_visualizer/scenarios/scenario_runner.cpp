#include "tools/physics_visualizer/scenarios/scenario.hpp"
#include "tools/physics_visualizer/scenarios/cases/scenario_cases.hpp"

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

	add(scenarios::MakeDropSettleScenario());
	add(scenarios::MakeTiltedRecoveryScenario());
	add(scenarios::MakeTrackDriveScenario());
	add(scenarios::MakeSeamDigScenario());
	add(scenarios::MakeHorizontalDigScenario());
	add(scenarios::MakeHoverSlalomScenario());
	add(scenarios::MakeWallImpactScenario());
	add(scenarios::MakeParticleChamberScenario());
	add(scenarios::MakeCornerEdgePokeScenario());
	add(scenarios::MakeGearCornerStepScenario());
	add(scenarios::MakeSpinningRicochetScenario());
	add(scenarios::MakeHypersonicImpactScenario());
	add(scenarios::MakeHighSpeedGapJumpScenario());
	add(scenarios::MakeHighSpeedDropScenario());
	add(scenarios::MakeHighSpeedCornerDropScenario());
	add(scenarios::MakeDiagonalCeilingImpactScenario());
	add(scenarios::MakeUpwardCornerWedgeScenario());
	add(scenarios::MakeCeilingSlideSteerScenario());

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

	char* endptr = nullptr;
	const long num = std::strtol(id_or_slug.c_str(), &endptr, 10);
	if (endptr && *endptr == '\0') {
		if (num >= 1 && static_cast<size_t>(num) <= all.size()) {
			return static_cast<size_t>(num - 1);
		}
		return std::nullopt;
	}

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
