---
description: Shared headless physics scenarios runner and genuine 3D debug overlay rules in src/tools/physics_visualizer/scenarios/.
---

# `src/tools/physics_visualizer/scenarios/` — Physics Test Scenarios & 3D Debug Overlay

Part of `dg4_scenarios` (links `dg4_sim`, zero OpenGL or window dependencies) so **both** `physics_visualizer` and headless `dg4_tests` execute the exact same scenarios.

## Components

- `scenario.hpp` / `scenario_runner.cpp`: `PhysicsScenario`, `ScenarioMetrics`, `ScenarioRunner`, `FindScenarioIndex()`, `FilterScenariosByCategory()`, `RunScenarioHeadless()`, and deterministic catalog registration.
- `cases/`: **One isolated `.cpp` file per scenario** (`01_drop_settle.cpp` .. `13_high_speed_gap_jump.cpp`) + `scenario_cases.hpp` factory declarations.
- `debug_overlay.{hpp,cpp}`: `PhysicsDebugOverlay` emits genuine 3D ray-traced velocity arrows (green), net force arrows (red), track gear suspension struts (cyan), gear/OBB contact points & normals (yellow/magenta), and active dig-cell outlines directly into `RenderScene`.

## Adding a New Scenario (Zero Edits to Existing Scenarios)

1. Create a new file `src/tools/physics_visualizer/scenarios/cases/NN_<slug>.cpp` returning a `PhysicsScenario` with a unique `slug`, `category`, deterministic `seed`, and `verify` predicate.
2. Declare its factory in `src/tools/physics_visualizer/scenarios/cases/scenario_cases.hpp`.
3. Register one `add(scenarios::Make...());` line in `BuildScenarios()` (`src/tools/physics_visualizer/scenarios/scenario_runner.cpp`) — sequential `id`s are auto-assigned.
4. Add the new `.cpp` path to both `CMakeLists.txt` and `Makefile`.
5. Never edit existing `cases/*.cpp` files unless intentionally fixing a bug in that specific scenario.
