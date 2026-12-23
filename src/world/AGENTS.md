---
description: Simulation world ownership, 4-phase adaptive loop, and scene extraction boundary in src/world/.
---

# `src/world/` — Headless 3D Simulation World

Part of `dg4_sim`. Must have **zero OpenGL or `platform/window` dependencies** so full physics & scene extraction remain headless-testable in WSL.

## Submodules

- `terrain/`: `16x16` chunked `WorldGrid`, `BlockDef` registry, dirty-cached block meshes.
- `pod/`: Articulated 3D `Pod` (`Body`, `PodPropeller`, 50-blade `PodDrill`, dual sprung `PodTracks`), `PodControlInput`, `PodStats`.
- `particles/`: Contiguous pools of genuine 3D `GravelSystem` and translucent 3D `FumeSystem`.
- `props/`: Pre-transformed static 3D OBJ models (`StaticProp`, e.g., `GasStation.obj`).
- `world.{hpp,cpp}`: Owns all simulation state, `Rng`, and `WorldEvents`.

## Lifecycle Contract

1. `InitRenderResources(RenderScene&, asset_dir)`: Registers persistent materials/textures once (capturing the `Soil.png` atlas handle for the analytic back wall) and loads static props.
2. `Advance(frame_dt, PodControlInput, cull_bounds)`: Clamps `frame_dt <= 0.05s`, executes synchronized 4-phase adaptive substeps (`dt in [1e-6, safe_dt]`), drains `step_events_` to spawn 3D `Gravel`/`Fume`, advances `cloud_time_` and the animated day/night clock (`time_of_day_`, `[0, 24)` hours; scrub with `[`/`]`, pause with `P`), and exposes `LastFrameEvents()`.
3. `ExtractRenderScene(RenderScene&, CameraState, w, h)`: Calls `scene.BeginFrame()`, populates `scene.Sky()` via `sky::UpdateTimeOfDay`, emits visible terrain chunks, props, pod, 3D gravel, 3D fume, and dynamic point lights (scaling surface fill lights down so sun/moon + headlights dominate).

## Extension Guidelines

- Add new gameplay systems (ores, fuel, hull, stations, day/night cycle) inside `world/` consuming `WorldEvents` and `PodStats` — never couple them to `GameApp` or OpenGL.
