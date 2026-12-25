---
description: Interactive 3D physics visualizer controls, pagination, CLI filters, and diagnostics in src/tools/physics_visualizer/.
---

# `src/tools/physics_visualizer/` — 3D Physics Simulation Visualizer

Executable target `physics_visualizer` (links `dg4_scenarios` + `dg4_render_gl`). Designed to scale cleanly to 10+ / 100+ scenarios.

## Module Layout

- `scenarios/`: Shared headless physics scenarios runner, isolated `cases/*.cpp`, and genuine 3D `PhysicsDebugOverlay` (zero GL/window deps, linked via `dg4_scenarios`).
- `visualizer_cli.{hpp,cpp}`: Scenario catalog/controls formatting, `?` HUD help text, and `--headless` batch runner (zero GL/window deps).
- `visualizer_app.{hpp,cpp}`: Interactive OpenGL 4.3 GUI loop, orbit/follow camera, time-scaling, single-step, 3D debug overlay toggle, and `?` HUD overlay.
- `main.cpp`: Thin CLI parser, scenario/category filtering, and logging bootstrap.

## Modes & CLI

- **List Catalog**: `physics_visualizer --list` (optional `--category <name>`)
- **Headless CLI Suite**: `physics_visualizer --headless` (optional `--scenario <id|slug>` or `--category <name>`) — runs with zero GUI/GL requirements and exits non-zero on any physics invariant failure.
- **Interactive 3D Ray-Traced GUI** (default, Windows preview / Linux X11):
  - `[` / `]` or `P` / `N`: Previous / Next scenario (wraps across any count `1..N`)
  - `PageUp` / `PageDown` (or `Tab`): Previous / Next page of 10 scenarios
  - `1..9`, `0`: Quick-jump to slots `1..10` on the current page | `L`: Print full catalog | `?` (or `/`): Toggle on-screen help overlay (+ print controls to console); `Esc` closes help when open
  - `Space`: Pause/Resume | `E` / `Q`: Single-step (`1/60s` / `1/240s`) | `F2`/`F3`/`F4`: Time scale (`0.1x..2.0x`) | `F5`: Reset scenario
  - `F6`: Toggle genuine 3D physics debug overlay | `F7`: Manual `W/A/S/D` vs Scripted pilot
  - `F8`: 3D Orbit Camera vs Smooth Follow Camera | `T/G/F/H/R/Y` + `Z/X` + `F1`: Camera controls
  - Writes diagnostic log to `<repo-root>/physics_visualizer.log`.
