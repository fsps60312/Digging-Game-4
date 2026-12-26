---
description: Static 3D OBJ prop wrappers in src/world/props/.
---

# `src/world/props/` — Static 3D Props

- `static_prop.hpp`: Loads Wavefront `.obj` models (with optional `.mtl` material registration into `RenderScene`, guarding against Blender's `Ka 1 1 1` white-ambient export quirk), pre-transforms triangles into world space, and caches XY bounds for fast viewport culling in `World::ExtractRenderScene()`.
- Hosts all 5 Digging Game 2 surface stations at `gx ∈ {-30, -15, 0, +15, +30}` (`y = -4 * kBlockHeight`):
  - `gx = -30`: `GasStation.obj` (rotated `+90°` around Y, `.mtl` enabled)
  - `gx = -15`: `OreProcessingZone.obj` (+ 3 animated 3D chimney smoke emitters)
  - `gx =   0`: `MaintenancePlant.obj`
  - `gx = +15`: `UpgradePlant.obj`
  - `gx = +30`: `GroceryStore.obj`
- Also hosts twin boundary `DangerSign.obj` props at both ends of the main map (`gx = -51` / `x = -303.0` and `gx = +50` / `x = +303.0`, `z = -5.0`, rotated `±10°` around Y).
- `traffic_cone_system.{hpp,cpp}`: Genuine 3D procedural traffic cones (`cone_rubber`, `cone_orange`, `cone_white`) placed beyond both Danger Signs (`x = ±307.5..±319.5`, 5 per side, staggered in Z) and simulated with double-precision 6-DOF `RigidBody3D` physics and a PGS sequential-impulse solver against ground/blocks, Danger Signs, L-shaped guardrails, the 3D Pod hull/drill/tracks, and neighboring cones.
- `guard_rail_system.{hpp,cpp}`: Procedural 3D L-shaped industrial steel guardrails (`rail_steel`, `rail_dark`, `rail_yellow`, `rail_black`, `rail_white`, `rail_amber`) running from each Danger Sign (`x = ±305.6`) along the rear shoulder (`z = -4.4`) to `x = ±324.0`, then turning 90° across the road (`z ∈ [-4.4, +2.35]`, height `3.70`) to block driving so the player must fly over them.
