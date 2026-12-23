---
description: Double-precision rigid body dynamics and collision interface invariants in src/physics/.
---

# `src/physics/` — Precision Rigid-Body Physics Primitives

Part of `dg4_sim` (zero OpenGL, zero OS input, zero rendering dependencies).

## Components

- `rigid_body.{hpp,cpp}`: Double-precision 2.5D `RigidBody` (`position`, `velocity`, `force`, `theta`, `omega`, `alpha`, `mass`, `moment_of_inertia`) with previous-step snapshot (`prev_*`) for trapezoidal integration and collision rollback.
- `collision_world.hpp`: Abstract `ICollisionWorld` spatial query & digging contract (`IsCollidable`, `WorldToCell`, `CellCenter`, `HasBlock`, `SetBlockDigState`, `DestroyBlock`).

## Numerical Stability Invariants

1. **4-Phase Adaptive Stepping**: Callers MUST execute phases in lockstep across all coupled rigid bodies:
   - `ResetForces()` -> `ComputeForces()` -> `GetMaxSafeDt(remaining, max_step)` -> `UpdateVelocity(dt)` -> `UpdatePosition(dt)`.
2. **Kinematic Step Bound**: `GetMaxSafeDt` solves $v\,\Delta t + \frac{1}{2}a\,\Delta t^2 \le \Delta s_{\max}$ so fast motion or stiff track suspension springs never tunnel through blocks.
3. **Trapezoidal Position Integration**: `UpdatePosition` advances using `0.5 * (prev_velocity + velocity) * secs` (and `0.5 * (prev_omega + omega) * secs`) and saves `prev_*` so `RollbackPosition()` can cleanly undo penetrating body steps.
4. Keep `physics/` strictly double-precision (`double`) and decoupled from `WorldGrid` concrete storage via `ICollisionWorld`.
