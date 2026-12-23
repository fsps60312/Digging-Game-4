---
description: Headless verification test suite guidelines for tests/.
---

# `tests/` — Headless Verification Suite

## Core Rule: Always Headless (Zero GL / Window Dependencies)

`dg4_tests` links **only** `dg4_sim`, `dg4_render_cpu`, and `dg4_core`. Never include `gl_loader.hpp`, `window.hpp`, or `raytracer_renderer.hpp` here so tests always build and run in WSL/CI with no display server (`DISPLAY` unset).

## Running Tests

- WSL/Linux: `make test` (or `make -j4 && make test`)
- Windows (CMake/CTest): `ctest --test-dir build -C Release --output-on-failure`

## Current Coverage (`tests/test_main.cpp`)

1. `TestMathAndFp16`: `Mat4` `InverseRigid`/`Inverse` identity round-trip + 10,000+ conservative FP16 rounding checks (`lo <= f <= hi`).
2. `TestPngAndObjLoaders`: Decodes all 16 real `50x50` block PNGs + `GasStation.obj` (`278` tris).
3. `TestBvh4Parity`: Verifies `BVH2`/`BVH4` invariants and 100% ray-hit parity against brute-force Möller-Trumbore across 1,500 random rays for both `SBVH=OFF` and `SBVH=ON`.
4. `TestPhysicsLandingFlightDiggingAnd3DParticles`: Simulates 4-phase adaptive physics for pod landing, stability, downward block digging + shaft centering, genuine 3D `Gravel` & translucent 3D `Fume` emission (asserting zero material table growth), BVH4 scene packing, and propeller flight lift.

## When Adding Features

Every new math primitive, asset decoder, block mechanic, physics interaction, or BVH optimization should add a deterministic assertion in `tests/` before committing.
