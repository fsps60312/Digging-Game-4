---
description: 3D model format conventions for assets/models/.
---

# `assets/models/` — Static 3D Mesh Assets

- Store static 3D meshes as **Wavefront `.obj`** (+ optional `.mtl`) so they load cleanly via `src/assets/obj_loader.cpp` with zero external libraries (no Assimp).
- Organize each prop/station in its own subdirectory (e.g., `gas_station/`).
- Keep triangle counts reasonable for real-time per-frame BVH4 ray tracing (a few hundred to a few thousand triangles per surface structure) and ensure outward CCW triangle winding (backfaces are culled in `shaders/raytrace.comp`).
- All models here should be inspectable directly via future standalone asset viewers sharing `dg4_core` + `dg4_render_gl`.
