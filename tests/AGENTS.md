---
description: Headless verification test suite guidelines for tests/.
---

# `tests/` — Headless Verification Suite

## Core Rule: Always Headless (Zero GL / Window Dependencies)

`dg4_tests` links **only** `dg4_scenarios`, `dg4_sim`, `dg4_render_cpu`, and `dg4_core`. Never include `gl_loader.hpp`, `window.hpp`, or `raytracer_renderer.hpp` here so tests always build and run in WSL/CI with no display server (`DISPLAY` unset).

## Running Tests

- WSL/Linux: `make test` (or `make -j4 && make test`)
- Windows (CMake/CTest): `ctest --test-dir build -C Release --output-on-failure`

## Modular Test Structure (Keep Includes Focused)

- `test_harness.hpp` & `test_main.cpp`: Shared `EXPECT_TRUE` / `EXPECT_NEAR` assertions and thin test runner (zero engine headers in `test_main.cpp`).
- `test_core_math.cpp`: `Mat4` `InverseRigid`/`Inverse`, `TransformNormal`, and 10,000+ conservative FP16 rounding checks.
- `test_version.cpp`: SemVer 2.0.0 parsing/precedence, `VERSION` parity, release gallery layout (`failed/`/`iterations/`/`passed/`), and full directory-doc invariant.
- `test_collision2d.cpp`: Analytical full-perimeter 2D Circle, OBB, and Rounded-Roof vs. AABB solvers (including `r × n == 0` ceiling invariance).
- `test_assets.cpp`: Zero-dependency PNG decoder (all 16 block PNGs) and Wavefront OBJ loader (`GasStation.obj`).
- `test_render.cpp`: `BVH2`/`BVH4` parity across 1,500 random rays (`SBVH=OFF/ON`) and CPU `HudOverlay` rasterizer tests.
- `test_pod_and_world.cpp`: Pod headlight ray-cast clearance, spotlight cone self-shielding, smooth vertex normals, 4-phase adaptive physics, digging, and genuine 3D `Gravel`/`Fume` particles.
- `test_world_gen.cpp`: Digging Game 2 block catalog (all 16 blocks), normal-distribution depth stratification, 20% cave porosity, surface station `Ground` foundations, and `IsDrillable()` checks.
- `test_scenarios.cpp`: All shared physics simulation scenarios (`src/apps/physics_visualizer/scenarios/cases/*`) and 3D `PhysicsDebugOverlay` emission.
- `test_perf_budget.cpp`: Device-agnostic performance regression budgets (static shader complexity & SSBO orphaning guards, deterministic BVH4/traversal/upload budgets across 3 views, physics substep budget, and self-calibrated `sky::Backdrop` vs. `BVH4::TraceRay` cost ratio).

## When Adding Features

Add tests to the matching domain file (or a new focused `test_<domain>.cpp` registered in both `CMakeLists.txt` and `Makefile`) rather than bloating a single translation unit.
