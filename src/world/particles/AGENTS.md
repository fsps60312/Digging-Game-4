---
description: Genuine 3D pooled Gravel and translucent Fume particle system rules in src/world/particles/.
---

# `src/world/particles/` — Genuine 3D Particle Systems

## Mandate: Genuine 3D Ray-Traced Meshes Only

Both `GravelSystem` and `FumeSystem` MUST remain genuine 3D objects emitting real 3D triangles into `RenderScene` (never 2D billboard/screen-space hacks).

## Implementation (`particle_systems.{hpp,cpp}`)

- **`GravelSystem`**:
  - Flat contiguous `std::vector<GravelParticle>` (swap-and-pop deletion when exiting `visible_bounds`).
  - Full 4-phase rigid-body gravity integration + 3-axis tumbling Euler angles.
  - Emits scaled 3D cubes (`unit_cube_`, 12 tris each) using a single `"gravel"` material.
- **`FumeSystem`**:
  - Flat contiguous `std::vector<FumeParticle>` (swap-and-pop when `elapsed >= duration`).
  - Emits spinning 3D regular tetrahedra (`unit_tetrahedron_`, 4 outward-facing triangles each — visible from every camera angle).
  - **Zero material table churn**: Shares ONE static `"fume"` material (`alpha = 1.0f`) and passes continuous per-particle fading opacity in `Triangle::alpha_scale`.
  - **Visibility cutoff**: Skips emitting particles with `alpha <= 0.01f` to avoid wasted translucent ray-tracing layers on invisible tail puffs.

## Performance Notes

- Never register/delete materials per particle or per frame (CSRT's old `"fume_<id>"` pattern leaks/churns GPU buffers).
- Keep `Fume` geometry compact (tetrahedron/octahedron) and rely on `shaders/raytrace.comp`'s translucency layer cap (`MAX_LAYERS = 8`) + faint-smoke shadow skip to maintain smooth frame rates on integrated GPUs.
