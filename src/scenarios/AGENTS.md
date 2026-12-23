---
description: Shared headless physics scenarios and genuine 3D debug overlay rules in src/scenarios/.
---

# `src/scenarios/` — Physics Test Scenarios & 3D Debug Overlay

Part of `dg4_scenarios` (links `dg4_sim`, zero OpenGL or window dependencies) so **both** `physics_visualizer` and headless `dg4_tests` execute the exact same scenarios.

## Components

- `scenario.hpp` / `scenarios.cpp`: `PhysicsScenario`, `ScenarioMetrics`, `ScenarioRunner`, `FindScenarioIndex()`, `FilterScenariosByCategory()`, `RunScenarioHeadless()`, and the registered physics scenario catalog.
- `debug_overlay.{hpp,cpp}`: `PhysicsDebugOverlay` emits genuine 3D ray-traced velocity arrows (green), net force arrows (red), track gear suspension struts (cyan), contact markers (yellow/magenta), and active dig-cell outlines directly into `RenderScene`.

## Scalability & Rules

- **No scenario count cap**: `BuildScenarios()` auto-assigns sequential `id` (`1..N`). Always give every new scenario a unique lowercase hyphenated `slug` (e.g., `"lava-buoyancy"`) and a `category` tag (`"Suspension"`, `"Tracks"`, `"Digging"`, `"Flight"`, `"Collision"`, `"Particles"`, etc.).
- Keep `dg4_scenarios` strictly GL-free and deterministic (seeded via `PhysicsScenario::seed`).
- Every new scenario MUST include a `verify` predicate so `dg4_tests` and `physics_visualizer --headless` automatically enforce its invariants.
