---
description: Application orchestration, camera controller, input mapping, and telemetry rules in src/game/.
---

# `src/game/` — Application Loop & Camera Controller

Linked only into the `digging_game` executable (keeps `dg4_sim` and `dg4_render_gl` clean for asset viewers and tests).

## Components

- `camera_controller.{hpp,cpp}`: Smooth follow camera with velocity lookahead and dynamic Z distance (`UpdateFollow`), plus manual offset (`T/G/F/H/R/Y`), FoV (`Z/X`), and reset (`F1`).
- `game_app.{hpp,cpp}`: Wires `PlatformWindow`, `RaytracerRenderer`, `RenderScene`, `World`, and `CameraController`. Maps `InputState` to semantic `PodControlInput` (`W/A/S/D` or Arrow keys).
- `../main.cpp`: CLI argument parsing (`--width`, `--height`, `--vsync`, `--no-vsync`, `--no-sbvh`, `--assets`, `--shaders`, `--log`), `ResolveProjectPaths()`, logger + crash handler init, and top-level exception catch.

## Runtime Diagnostics & Frame Pacing

- **VSync defaults to `true`** (`--no-vsync` to uncap) to avoid flooding integrated GPUs (e.g., Intel Iris Xe) with deep command queues.
- **First-frame check**: Runs `gl::CheckErrors("FirstFrame")` and logs initial triangle/BVH4/light/material/texture counts.
- **Stall breakdown**: Any frame exceeding `100 ms` automatically logs `[WARN] [STALL]` with exact `poll / phys / extract / render / swap` ms timings.
- **1 Hz telemetry**: Updates the window title and logs `[INFO] [PERF]` with FPS, triangles, BVH4 nodes, substeps, pod pose, and active 3D particle counts.
