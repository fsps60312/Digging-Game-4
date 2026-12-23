---
name: raytracer-shader-and-bvh
description: >-
  Use this skill when modifying shaders/raytrace.comp, BVHBuilder, RenderScene GPU
  SSBO layouts, lighting, translucency, or ray-tracing performance optimizations.
---

# Ray Tracer Shader & BVH4 Modification Guide

## 1. Binary ABI Checklist (CPU <-> GPU)

Whenever changing any SSBO struct or binding, update **all four** sites together and keep `static_assert` sizes exact:

1. `src/render/bvh_builder.hpp` (`BVHNodeData` = 32 B, `BVH4NodeData` = 64 B)
2. `src/render/render_scene.hpp` (`TriangleGeomData` = 36 B, `TriangleAttrData` = 80 B, `GpuMaterialData` = 64 B)
3. `src/render/render_scene.cpp` (`RenderScene::PackGpuBuffers`)
4. `shaders/raytrace.comp` (`TriangleAttr`, `Material`, `BVH4Node`, and SSBO bindings `0..5`)

SSBO binding map:
- `0`: `triangle_geom` (flat `float[]`, 9 floats/tri)
- `1`: `materials` (`Material[]`)
- `2`: `textures` (`vec4[]`, re-uploaded only when `TextureVersion()` increments)
- `3`: `lights` (`int light_count` + 12B pad + `vec4[]`)
- `4`: `bvh_nodes` (`BVH4Node[]`)
- `5`: `triangle_attr` (`TriangleAttr[]`, includes `float alpha_scale`)

## 2. Intel Iris Xe & Windows TDR Performance Rules

1. **SLM Short-Stack**: Keep `s_stack[4][64]` + `s_stack_aux[4][64]` at `<= 2 KB/workgroup` (`32 B/pixel`). Never remove the `sp < 24` bounds checks in `PUSH_BVH` / `PUSH_HIT`.
2. **Translucency Safety**: Always keep a hard upper bound on translucency layers (`MAX_LAYERS <= 8..12`) in `RayTracing()` and avoid casting 4 shadow rays per faint smoke layer (`alpha < 0.25f`). Unbounded translucency over 180+ genuine 3D `Fume` tetrahedra triggers Windows 2-second GPU TDR resets.
3. **Traversal Branches**: Do not collapse BVH4 `if/else` child selection into ternaries or interleave AABB tests with child loads.
4. **Watertight FP16 Bounds**: Always pack BVH4 child bounds with `FloatToHalfConservative(min, true)` and `FloatToHalfConservative(max, false)`.

## 3. Verification Steps

1. Update CPU reference `BVHBuilder::TraceRayBVH4()` if BVH4 encoding changes.
2. Run `make -j4 && make test` and confirm `TestBvh4Parity` passes for both `SBVH=OFF` and `SBVH=ON` with zero misses vs brute force.
3. After Windows preview, inspect `digging_game.log` for zero `[GL_DBG]`/`[SHADER]`/`[STALL]` lines and stable FPS under dense smoke + digging.
