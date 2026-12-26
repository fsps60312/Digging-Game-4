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
- `traffic_cone_system.{hpp,cpp}`: Genuine 3D procedural traffic cones (`cone_rubber`, `cone_orange`, `cone_white`) placed beyond both Danger Signs (`x = ±307.5..±319.5`, 5 per side, staggered in Z) and simulated with double-precision 6-DOF `RigidBody3D` physics and a PGS sequential-impulse solver against ground/blocks, Danger Signs, the 3D Pod hull/drill/tracks, and neighboring cones.
