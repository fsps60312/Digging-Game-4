---
description: Main digging_game application orchestration, input mapping, and telemetry rules in src/apps/digging_game/.
---

# `src/apps/digging_game/` — Main Game Application Loop

Executable target `digging_game` (links `dg4_sim` + `dg4_render_gl`; keeps reusable engine libraries clean for viewers and tests).

## Components

- `game_app.{hpp,cpp}`: Wires `PlatformWindow`, `RaytracerRenderer`, `RenderScene`, `World`, and shared `CameraController` (`src/render/camera_controller.{hpp,cpp}`). Maps `InputState` to semantic `PodControlInput` (`W/A/S/D` or Arrow keys).
- `main.cpp`: CLI argument parsing (`--version`/`-v`, `--width`, `--height`, `--vsync`, `--no-vsync`, `--no-sbvh`, `--assets`, `--shaders`, `--log`), `ResolveProjectPaths()`, logger + crash handler init, and top-level exception catch.

## Runtime Diagnostics & Frame Pacing

- **VSync defaults to `true`** (`--no-vsync` to uncap) to avoid flooding integrated GPUs (e.g., Intel Iris Xe) with deep command queues.
- **First-frame check**: Runs `gl::CheckErrors("FirstFrame")` and logs initial triangle/BVH4/light/material/texture counts.
- **Stall breakdown**: Any frame exceeding `100 ms` automatically logs `[WARN] [STALL]` with exact `poll / phys / extract / render / swap` ms timings.
- **1 Hz telemetry**: Updates the window title and logs `[INFO] [PERF]` with FPS, triangles, BVH4 nodes, substeps, pod pose, and active 3D particle counts.
