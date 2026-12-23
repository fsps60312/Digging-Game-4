---
description: Interactive 3D physics visualizer controls, headless mode, and diagnostics in src/tools/physics_visualizer/.
---

# `src/tools/physics_visualizer/` — 3D Physics Simulation Visualizer

Executable target `physics_visualizer` (links `dg4_scenarios` + `dg4_render_gl`).

## Modes

- **Interactive 3D Ray-Traced GUI** (default, Windows preview / Linux X11):
  - `1..8`: Switch scenario | `Space`: Pause/Resume | `E`/`Q`: Single-step (`1/60s` / `1/240s`)
  - `F2`/`F3`/`F4`: Time scale (`0.1x..2.0x`) | `F5`: Reset scenario
  - `F6`: Toggle genuine 3D physics debug overlay | `F7`: Manual `W/A/S/D` vs Scripted pilot
  - `F8`: 3D Orbit Camera vs Smooth Follow Camera | `T/G/F/H/R/Y` + `Z/X` + `F1`: Camera controls
  - Writes diagnostic log to `<repo-root>/physics_visualizer.log`.
- **Headless CLI Suite** (`--headless` or `--run-all`, optionally `--scenario N`):
  - Runs the shared scenario suite with zero GUI/GL requirements and exits non-zero on any physics invariant failure.
