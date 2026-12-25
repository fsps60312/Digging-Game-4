# Digging Game 4 — `v0.8.0`

**Release Date**: 2026-12-26  
**Commit Range**: `06bcab2`..`9d46a9b`  
**Git Tag**: `v0.8.0` (`HEAD` after release commit)  
**Changelog**: [`CHANGELOG.md`](CHANGELOG.md)  
**Gallery**: [`gallery/README.md`](gallery/README.md) (0 failed, 0 iterations, 4 passed)

## Overview

Moves the browser port onto the **native C++23 engine compiled to WebAssembly** (`wasi-sdk` `clang++ 19.1.5` reactor) with deterministic GLSL→ES3/WGSL sky compilation, cutting handwritten JS+tool code by **69%** (`283.5 KB` → `87.5 KB`). Also delivers **arbitrary-X non-repeating 6-landform far terrain** with ~60× faster chunk baking, **bilinear terrain/livery filtering & sub-pixel jitter**, **screen-consistent virtual sun look-at & viewport-anchored sky spectacles**, a **device-agnostic performance benchmark suite**, and the **independent `www/` developer ideas site**.

## Highlights

- **Native C++23 WebAssembly web port** (`50cf694`, `9e2d162`, `40b5f12`, `9d46a9b`):
  - Compiles `dg4_core`, `dg4_render_cpu`, `dg4_sim`, and `camera_controller.cpp` directly to `build/wasm/dg4_engine.wasm` (`403.6 KB` raw / `140.6 KB` deflate-raw / `187.5 KB` base64; 9 WASI imports, 30 exports) with zero external dependencies.
  - Compiles `shaders/raytrace.comp`'s `SkyPcg..SkyBackdrop` section deterministically to both mobile-safe GLSL ES 3.00 and WebGPU WGSL in `web/tools/cpp2js.js`.
  - Deletes duplicated handwritten JS modules (`01-math-and-assets.js`, `02-bvh.js`, `03-sky.js`, `04-physics-and-world.js`), reducing JS + `cpp2js.js` from `283.5 KB` to **`87.5 KB`** (`106.1 KB` including `src/apps/web_wasm/wasm_bridge.cpp`), with both `web/index.html` (`322.9 KB`) and `web/blogspot-post.html` (`323.0 KB`) well below Blogspot's `512 KB` cap.
  - Fixed textured block materials showing a green tint in WebGL 2 / WebGPU by emitting neutral white `(1, 1, 1)` diffuse (`0.52` gray for `soil_back_wall`) in `wasm_bridge.cpp`, covered by an automated regression check.
- **Arbitrary-X non-repeating far terrain & ~60× faster baking** (`df1c0cb`, `001d171`):
  - Replaced periodic wrapping with native arbitrary-X generation across 6 landforms (`plains`, `plateaus`, `hills`, `mountains`, `beaches`, `bays`) using 64-bit coordinate-safe hashing, streamed through a bounded LRU chunk cache (`18` reusable texture slots).
  - Random 64-bit startup world seed per launch (`--seed <uint64>` in `digging_game`, `?seed=<uint>` in Web) plus `asset_viewer` seed refresh and Far-X verification scenarios (`scene-far-x-aerial` at `x = +120,000`, `scene-far-x-negative` at `x = -85,000`).
- **Ray-tracing quality & sky tracking upgrades** (`00031b2`, `2dc1d52`, `2f40042`):
  - Bilinear filtering for terrain and Pod livery textures, plus zero-extra-ray sub-pixel jitter antialiasing.
  - Screen-consistent virtual sun look-at (`sky::ComputeVirtualSunPosition`) for visible Cute Sun head tracking, and viewport-anchored random sky events with cancellation-free ray math across CPU, OpenGL 4.3, WebGL 2, and WebGPU.
- **Benchmarks & developer site** (`06bcab2`, `722b8ba`):
  - Device-agnostic C++ & Web performance regression benchmark suite (`tests/test_perf_budget.cpp` and shader/upload budgets in `web/test_verify.js`).
  - Independent `www/` developer ideas website (`node www/test_verify.js`).
