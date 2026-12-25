---
description: Per-scenario isolation rules for individual physics test case files in src/tools/physics_visualizer/scenarios/cases/.
---

# `src/tools/physics_visualizer/scenarios/cases/` — Individual Physics Scenario Cases

Each `.cpp` file in this directory defines **exactly one** self-contained `PhysicsScenario` factory function declared in `scenario_cases.hpp`.

## Isolation Invariant

- **One file per scenario**: Naming convention `NN_<snake_slug>.cpp` (e.g., `14_lava_buoyancy.cpp`).
- **Do not modify existing case files** when adding new scenarios — git diffs for a new scenario should show only the new file plus 1-line registrations in `scenario_cases.hpp`, `scenario_runner.cpp`, `CMakeLists.txt`, and `Makefile`.
- Keep every case strictly deterministic (explicit `seed`), GL-free, and equipped with a `verify` predicate enforced automatically by `dg4_tests` and `physics_visualizer --headless`.
