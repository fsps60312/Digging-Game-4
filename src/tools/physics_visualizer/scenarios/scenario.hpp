#pragma once

#include "core/math.hpp"
#include "render/render_scene.hpp"
#include "world/pod/pod_controls.hpp"
#include "world/world.hpp"

#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <vector>

namespace dg4 {

struct ScenarioMetrics {
	double elapsed = 0.0;
	int total_substeps = 0;
	double min_dt = 1e9;
	double max_dt = 0.0;
	double peak_speed = 0.0;
	double peak_abs_theta = 0.0;
	double min_x = 1e9, max_x = -1e9;
	double min_y = 1e9, max_y = -1e9;
	int blocks_destroyed = 0;
	int pod_impacts = 0;
	size_t max_gravels = 0;
	size_t max_fumes = 0;
	bool ever_on_ground = false;
	bool ever_stable = false;
	bool all_finite = true;
};

struct PhysicsScenario {
	int id = 0;             // Auto-assigned 1..N on registration (scales beyond 10)
	std::string slug;       // Stable CLI identifier, e.g. "wall-impact"
	std::string category;   // Grouping tag, e.g. "Suspension", "Digging", "Flight"
	std::string name;
	std::string description;
	double default_duration = 5.0; // Scripted run length for headless verification
	uint64_t seed = 1001;

	std::function<void(World&)> setup;
	std::function<PodControlInput(double sim_time, const World&)> scripted_input;
	std::function<bool(const World&, const ScenarioMetrics&, std::string& out_summary)> verify;
};

const std::vector<PhysicsScenario>& GetAllPhysicsScenarios();

// Resolves a 1-based numeric ID ("12") or case-insensitive slug ("wall-impact") to a 0-based index.
std::optional<size_t> FindScenarioIndex(const std::string& id_or_slug);

// Returns 0-based indices of all scenarios matching `category` (case-insensitive; empty returns all).
std::vector<size_t> FilterScenariosByCategory(const std::string& category);

class ScenarioRunner {
public:
	void LoadScenario(size_t index, World& world);
	StepStats Step(double dt, World& world, const XYBounds& cull_bounds,
		bool manual_override = false, const PodControlInput& manual_input = PodControlInput{});

	bool Evaluate(const World& world, std::string& out_summary) const;

	size_t ScenarioIndex() const { return scenario_index_; }
	const PhysicsScenario& ActiveScenario() const;
	const ScenarioMetrics& Metrics() const { return metrics_; }
	PodControlInput LastInput() const { return last_input_; }

private:
	size_t scenario_index_ = 0;
	ScenarioMetrics metrics_;
	PodControlInput last_input_;
};

// Runs scenario `index` headlessly at fixed 60 Hz for its `default_duration` and verifies invariants.
bool RunScenarioHeadless(size_t index, RenderScene& scene, const std::string& asset_dir, std::string& out_report);

} // namespace dg4
