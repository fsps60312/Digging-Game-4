---
description: Shared headless physics scenarios and genuine 3D debug overlay rules in src/scenarios/.
---

# `src/scenarios/` — Physics Test Scenarios & 3D Debug Overlay

Part of `dg4_scenarios` (links `dg4_sim`, zero OpenGL or window dependencies) so **both** `physics_visualizer` and headless `dg4_tests` execute the exact same scenarios.

## Components

- `scenario.hpp` / `scenarios.cpp`: `PhysicsScenario`, `ScenarioMetrics`, `ScenarioRunner`, `RunScenarioHeadless()`, and 8 deterministic scenarios covering suspension settle, tilted drop recovery, track traction drive, seam-edge vertical digging, horizontal digging (right & left), hover/slalom flight, high-speed wall impact anti-tunneling, and dense 3D particle stress.
- `debug_overlay.{hpp,cpp}`: `PhysicsDebugOverlay` emits genuine 3D ray-traced velocity arrows (green), net force arrows (red), track gear suspension struts (cyan), contact markers (yellow/magenta), and active dig-cell outlines directly into `RenderScene`.

## Rules

- Keep `dg4_scenarios` strictly GL-free and deterministic (seeded via `PhysicsScenario::seed`).
- Every new scenario added to `BuildScenarios()` MUST include a `verify` predicate so `dg4_tests` and `physics_visualizer --headless` automatically enforce its invariants.
