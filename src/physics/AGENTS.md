---
description: Double-precision rigid body dynamics, full-perimeter 2D collision geometry, and collision interface invariants in src/physics/.
---

# `src/physics/` — Precision Rigid-Body Physics & Full-Perimeter 2D Collision

Part of `dg4_sim` (zero OpenGL, zero OS input, zero rendering dependencies).

## Components

- `rigid_body.{hpp,cpp}`: Double-precision 2.5D `RigidBody` (`position`, `velocity`, `force`, `theta`, `omega`, `alpha`, `mass`, `moment_of_inertia`) with previous-step snapshot (`prev_*`) for trapezoidal integration and collision rollback.
- `rigid_body_3d.{hpp,cpp}`: Double-precision 6-DOF `Quatd` + `RigidBody3D` (`position`, `velocity`, unit-quaternion `orientation`, `angular_velocity`, principal-axis `inertia_local`, Euler gyroscopic coupling, and sleeping hysteresis) used by smashable 3D world props.
- `collision2d.{hpp,cpp}`: Exact analytical full-perimeter 2D intersection solvers:
  - `IntersectCircleAabb()`: Closest-point-on-AABB test across the full 360° circle perimeter (faces and diagonal corners).
  - `IntersectObbAabb()`: 4-axis SAT + incident edge clipping across the full oriented-rectangle perimeter (vertex-vs-face, edge-vs-edge, and block-corner-vs-OBB-edge-interior), with `blocked_face_mask` internal-edge suppression.
- `collision_world.hpp`: Abstract `ICollisionWorld` spatial query & digging contract (`IsCollidable`, `WorldToCell`, `CellCenter`, `HasBlock`, `GetBlockSolidBounds`, `CollectStaticObstacles` for indestructible non-grid `StaticBox2D` props like boundary guardrails, `SetBlockDigState`, `DestroyBlock`).

## Numerical Stability Invariants

1. **4-Phase Adaptive Stepping**: Execute `ResetForces()` -> `ComputeForces()` -> `GetMaxSafeDt(remaining, max_step)` -> `UpdateVelocity(dt)` -> `UpdatePosition(dt)` in lockstep across all coupled rigid bodies.
2. **Internal-Edge Anti-Snagging**: Resolve flat face contacts before corner contacts and suppress faces shared with adjacent full solid blocks so gears and OBBs glide smoothly across tiled block seams while still catching exposed corners cleanly.
3. Keep `physics/` strictly double-precision (`double`) and decoupled from concrete terrain storage via `ICollisionWorld`.
