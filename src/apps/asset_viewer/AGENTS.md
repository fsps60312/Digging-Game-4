---
description: Standalone 3D ray-traced asset viewer executable for OBJ models, articulated Pod, textured blocks, and genuine 3D particles.
---

# `src/apps/asset_viewer/` — 3D Ray-Traced Asset Viewer

Standalone executable target `asset_viewer` (links `dg4_sim` + `dg4_render_gl` and transitive core/platform/render_cpu libs; zero external dependencies) for inspecting every 3D asset in Digging Game 4 — plus arbitrary external Wavefront `.obj` files — using the engine's exact OpenGL 4.3 BVH4 ray tracer.

## Module Layout

- `asset_catalog.{hpp,cpp}`: Asset discovery (`assets/models/`, `assets/textures/blocks/`, CLI `.obj`, plus built-in verification scenarios), lazy loading, gallery assembly, and help/catalog formatting (zero GL/window deps).
- `verification_scenarios.{hpp,cpp}`: 19 built-in past & current visual verification scenario presets (`v0.5` Sky/Stations/Underground, `v0.6` Cute 3D Sun & Sky Spectacles, `v0.7` Real 3D Terrain & 6,371 km Curved Ocean Horizon, `v0.8` Native Arbitrary-X Non-Repeating Terrain) plus reusable headless `WorldScenarioSession` with live terrain seed refresh (zero GL/window deps).
- `studio_scene.{hpp,cpp}`: Studio floor plinth, 3D axes/AABB gizmo, 3-point lighting, live `Pod` + 3D `Gravel`/`Fume` showcase state, and `--headless` BVH4 verification (zero GL/window deps).
- `viewer_app.{hpp,cpp}`: Interactive OpenGL 4.3 window, orbit/turntable camera, input controls, and `?` HUD overlay.
- `main.cpp`: Thin CLI argument parser and logging bootstrap.

## Auto-Discovered & Built-In Assets

1. **CLI `.obj` models** (`--obj <path>` or positional `<file.obj>`).
2. **Articulated 3D Pod** (`pod`): Live kinematic showcase of the body, headlights, counter-rotating propeller (`F2`), 50-blade iris-folding drill (`F3`), 2×7-gear animated tracks (`F4`), and 180° facing turn (`F7`).
3. **Project `.obj` models** (`assets/models/**/*.obj`, e.g. `GasStation.obj`): Auto-centered onto `y=0`, with `M` toggling `.mtl` materials vs default CSRT game material.
4. **3D Terrain & Ore Block Gallery + Individual Blocks** (`assets/textures/blocks/*.png`): All 16 textured 3D cubes in a 4×4 gallery (`block-gallery`) and individually (`block-<name>`).
5. **Genuine 3D Particles Showcase** (`particles-3d`): Live emitter of tumbling 3D `Gravel` polyhedra and translucent spinning 3D `Fume` tetrahedra (`F2` pauses/resumes emission for orbit inspection).
6. **Visual Verification Scenarios** (`#25..#43`, category `Scenario`): All 19 historical & current world verification vistas (`scene-dawn`, `scene-noon`, `scene-afternoon`, `scene-afternoon-wide`, `scene-sunset-ore`, `scene-night`, `scene-underground`, `scene-sun-closeup`, `scene-sun-react`, `scene-sky-rocket`, `scene-sky-fireworks`, `scene-sky-meteor`, `scene-sunrise-horizon`, `scene-sunset-horizon`, `scene-aerial-sunset`, `scene-aerial-noon`, `scene-aerial-midnight`, `scene-far-x-aerial`, `scene-far-x-negative`).

## Modes & Controls

- **Interactive 3D Ray-Traced Studio** (default):
  - `[` / `]` or `P` / `N`: Previous / Next asset | `PageUp` / `PageDown` / `Tab`: Page by 10 | `1..9, 0`: Slot jump | `C`: Print catalog
  - `W/A/S/D` or Arrows (or `F/H/R/Y`): Orbit camera | `T/G` or `Q/E`: Zoom | `Z/X`: FoV | `Space`: Auto-turntable | `F1`: Reset framed view
  - `L`: Cycle lighting preset (`Studio` / `Headlight` / `Dramatic`) | `M`: Toggle OBJ `.mtl` vs default material
  - `F5`: Studio checkerboard plinth | `F6`: Genuine 3D XYZ axes & AABB wireframe gizmo
  - Scenario mode (`category == Scenario`): `W/A/S/D` or Arrows look | `T/G` or `Q/E` fwd/back | `F/H` strafe | `R/Y` altitude (`Shift` = 3×) | `Z/X` FoV | `Space` live day-cycle & animation | `F2` cycle Cute Sun expression | `F3` pod-reactive sun facing | `F4` cycle sky spectacle | `F5`/`F6` hold to scrub time | `F7` randomize terrain seed / `Shift+F7` reset seed | `F1` reset preset | `F8` Pod livery
  - `?` (or `/`): Toggle on-screen HUD help overlay (+ console controls) | `Esc`: Close help / Quit
- **Headless CLI Verification & Self-Inspection PNG Export** (WSL / CI, zero GPU/X11 needed):
  - `./build/make/asset_viewer --list`
  - `./build/make/asset_viewer --headless` (verifies loading, finite coordinates, and BVH2/BVH4 build across all 24 assets + 19 verification scenarios)
  - `./build/make/asset_viewer --asset pod --render-png out.png --views --ssaa` (renders a genuine CPU BVH4 ray-traced 2×2 multi-angle PNG contact sheet; supports `--yaw`, `--pitch`, `--dist-scale`, `--fov`, `--light 0..2`, `--livery 0..2`, `--no-floor`, `--gizmo`, `--no-mtl`, `--bg-black`, `--width`, `--height`)
  - `./build/make/asset_viewer --asset scene-far-x-aerial --render-png out.png --seed 0x123456789ABCDEF0` (renders any verification scenario by slug/ID; supports optional `--seed <uint64>`, `--time H`, `--fov D`, `--livery 0..2`, `--ssaa`, `--width`, `--height`)
  - `./build/make/asset_viewer --world-png world.png [--tod-sheet] [--time 0..24] [--cam-x/y/z V] [--look-y-offset V] [--underground]` (renders the full World vista including procedural sky, parallax hills/mountains, rear ground plane, soil back wall, all 5 stations, and pod)
  - Press `F12` in interactive GUI mode to save a ray-traced snapshot `<slug>_snapshot.png`.
