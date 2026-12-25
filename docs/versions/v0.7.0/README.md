# Digging Game 4 — `v0.7.0`

**Release Date**: 2026-12-26  
**Commit Range**: `76abee9`..`ffe6bfc`  
**Git Tag**: `v0.7.0` (`HEAD` after release commit)  
**Changelog**: [`CHANGELOG.md`](CHANGELOG.md)  
**Gallery**: [`gallery/README.md`](gallery/README.md) (5 failed, 6 iterations, 10 passed)

## Overview

Introduced the **planetary-scale curved-ocean cylinder & symmetric 1 AU Cute Sun orbit**, replaced costly per-pixel 3D terrain raymarching with a **BVH4 triangle-mesh `FarLandscapeMesh`** plus dynamic SSBO orphaning (~30× speedup back to locked **58–60 FPS** on Intel Iris Xe), added **17 built-in historical & current verification scenarios** to `asset_viewer`, and reorganized executables cleanly under `src/apps/`.

## Highlights

- **Real planetary scale ocean cylinder & symmetric 1:1 circle-on-cylinder 1 AU sun orbit** (`76abee9`, `6337ca3`):
  - Exact horizontal Earth-radius cylinder (`R_earth = 6,371 km`) curved behind twin snow-capped alpine massifs (`x ≈ ±235`) and a modest central headland (`x ≈ -6`), opening sunrise/sunset coastal bays at `x ≈ ±117` (`az = ±14.2°`).
  - Symmetric 1:1 circle-bent-parallel-on-cylinder orbit (`kSunOrbitHalfAngleDeg = 14.5°`, spanning `[-14.5°, +14.5°]`) for exact 50/50 day/night, constant radial distance `R_earth + 1 AU`, and uniform orbital speed.
- **BVH4 `FarLandscapeMesh` & SSBO orphaning — ~30× GPU speedup** (`ffe6bfc`):
  - Replaced ~305 lines of per-pixel 96-step terrain raymarching and analytic ground/wall special cases across OpenGL 4.3, CPU, WebGL 2, and WebGPU with 8 frustum-culled X-chunks covering `x ∈ [-920, +920]`, `z ∈ [-2.5, -1050]`, Sutherland-Hodgman shoreline clipping against `sea_y(z)`, smooth vertex normals, baked `512×256` biome/surf-foam texture, and `18×18 m` darkened `Soil.png` cave back-wall quads.
  - Added `gl::BufferSubData` and per-frame SSBO orphaning for all 5 dynamic GPU buffers, keeping WGSL `Uniforms` at `464` bytes and shrinking `web/index.html` from `262.5 KB` to `254.3 KB`.
  - Restored Windows Intel Iris Xe performance from **170–232 ms/frame (~5 FPS)** to locked **58–60.1 FPS (`16.6–17.2 ms` VSync-capped; ~7.2 ms actual CPU+GPU frame work)** even with `fume3d=180`.
- **17 built-in verification scenarios in `asset_viewer`** (`580f732`):
  - Added `verification_scenarios.{hpp,cpp}` (`WorldScenarioPreset` & `WorldScenarioSession`) covering `v0.5` Sky/World, `v0.6` Cute Sun & Sky Spectacles, and `v0.7` Curved Ocean, bringing the catalog to **41** verified entries with live fly/look controls, `Space` day-cycle playback, `F2`–`F6` controls, `F1` reset, adaptive `?` help, and `--asset <scene-slug> --render-png`.
- **Cleaner executable layout under `src/apps/`** (`aa58894`, `cc73bb1`):
  - Moved `src/scenarios/` under `src/apps/physics_visualizer/scenarios/`.
  - Rebranded `src/tools/` → `src/apps/`, moved `digging_game` into `src/apps/digging_game/`, and promoted shared `camera_controller.{hpp,cpp}` into `src/render/` (`dg4_render_gl`) with zero cross-app includes.
