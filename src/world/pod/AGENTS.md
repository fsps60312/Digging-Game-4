---
description: Articulated 3D Pod physics, suspension tracks, propeller, and drill invariants in src/world/pod/.
---

# `src/world/pod/` — Articulated 3D Mining Pod

## Components

- `pod_controls.hpp`: Semantic `PodControlInput` (`thrust`, `brake`, `left`, `right`), upgradeable `PodStats`, and `PodMaterialIds`.
- `pod.{hpp,cpp}`: Owns `body_rb_`, `PodPropeller`, `PodDrill`, `PodTracks`, digging state, and per-instance particle spawn accumulators (`gravel_accum_`, `fume_accum_`).
- `pod_propeller.{hpp,cpp}`: Counter-rotating 2-tier 3-blade rotor with aerodynamic drag, lift force, braking torque, and auto-fold/unfold.
- `pod_drill.{hpp,cpp}`: 50-blade iris-folding conical 3D drill (`fold_state`: `0` folded, `+1` horizontal, `-1` vertical downward).
- `pod_tracks.{hpp,cpp}`: Left/Right tracks at `z = ±1.75`, each with 7 sprung `Gear` rigid bodies, exact full-perimeter circle-vs-AABB collision (with face-before-corner internal-edge suppression), Coulomb slip friction feedback (`back_to_track_dv`), and dynamic `Tooth` links distributed around the exact belt tangent/arc chain length.

## Critical Invariants

1. **No OS/GLFW polling**: Physics consumes ONLY `PodControlInput` so AI controllers, replays, and headless tests drive the pod identically to live keyboard input.
2. **No circular pointers**: `Pod` passes a lightweight value `PodPoseRef` (`body_rb`, `mat_t`, `mat_z`, `mat_y`) down into `PodTracks`.
3. **No `static` local counters**: All accumulators live on `Pod` instances so multiple pods or world resets never leak state.
4. **Seam-safe downward digging**: `UpdateDigging()` smoothly centers `body_rb_.position.x` toward `world.CellCenter(cell).x` during `DigDirection::Down` so digging near a block border never snags on the adjacent block.
5. **dt safety**: `Pod::GetMaxSafeDt()` bounds `dt <= 1e-3` and enforces `body_radius / 5` and `gear.radius / 5` kinematic step limits.
