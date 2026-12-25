---
description: OpenGL 4.3 GLSL compute ray tracer and blit shader invariants in shaders/.
---

# `shaders/` — GLSL 4.30 Ray Tracer & Blit Shaders

## Files

- `raytrace.comp`: Primary OpenGL 4.3 compute shader (`layout(local_size_x = 8, local_size_y = 8) in`, 1 invocation = 1 pixel, writes `rgba16f` image unit `0`).
- `blit.vert` / `blit.frag`: Fullscreen triangle blit via `gl_VertexID` (no VBO needed; requires a bound dummy VAO in Core Profile) sampling `sampler2DRect u_rendered_texture`.

## Binary ABI Invariants (Must Match `src/render/`)

Every SSBO binding and struct layout MUST match `src/render/bvh_builder.hpp` and `src/render/render_scene.hpp`:

- `binding = 0`: `triangle_geom` — flat `float[]`, **9 floats (36 bytes)** per triangle (`v0.xyz, e1.xyz, e2.xyz`). Edges `e1`/`e2` are read first to reject backfaces before loading `v0`.
- `binding = 1`: `materials` — `Material[]`, **64 bytes** (`std430` padded; `float tex_filter` occupies offset 12..15: `0.0` = nearest for pixel-art blocks, `1.0` = bilinear for terrain/livery).
- `binding = 2`: `textures` — flattened `vec4[]` RGBA32F texels (`diffuse_texture = ivec3(w, h, offset)`, `z == -1` untextured).
- `binding = 3`: `lights` — `int light_count` (16B aligned header) + `vec4 buf_light[]` (`xyz = pos, w = power`).
- `binding = 4`: `bvh_nodes` — `BVH4Node[]`, **64 bytes** (1 L3 cache line, conservative FP16 bounds via `unpackHalf2x16`).
- `binding = 5`: `triangle_attr` — `TriangleAttr[]`, **80 bytes** (`uv0, uv1, uv2, int material_id, float alpha_scale, vec4 n0, vec4 n1, vec4 n2`, where `n0.w > 0.5` enables smooth per-vertex Phong normals).

## Procedural Sky, Far Landscape & Analytic Ground/Soil Wall

Driven by plain uniforms (`u_sky_enabled`, `u_sky_sun_*`, `u_sky_moon_*`, `u_sky_ambient`, `u_sky_zenith`, `u_sky_horizon`, `u_sky_cloud_color`, `u_sky_params`, `u_sky_geom`, `u_sky_soil_tex`) — zero SSBO ABI changes:

- **Mirror invariant**: Keep the `Procedural Sky & Far Landscape` GLSL section mathematically identical to `src/render/sky_model.cpp` so `asset_viewer --world-png` CPU renders match the GPU.
- **Analytic surfaces**: Rear ground plane (`y = surface_y`, `ground_far_z < z < slab_back_z`) and soil back wall (`z = slab_back_z - 0.02`, `y < surface_y`, sampling `Soil.png` from `buf_texture[]`), depth-tested against BVH4 hits and participating in shadow occlusion (`SkyAnalyticOccludes`). Sunlight/moonlight cut off below `surface_y`.
- **Far landscape & sky dome**: 4 parallax hill/mountain layers at `z ∈ {-90, -210, -520, -1200}` using 2D foliage/ridged-rock relief, organic snow lines, valley mist, aerial haze, sun/moon disks, 2-layer starfield, and self-shadowed drifting dome clouds.

## Critical Intel Iris Xe & Windows TDR Gotchas (Do Not Regress)

1. **SLM Short-Stack Budget**: `s_stack[4][64]` + `s_stack_aux[4][64]` = **2 KB/workgroup (32 B/pixel)**, staying below Iris Xe's 36 B/pixel occupancy limit. Always guard `PUSH_BVH`/`PUSH_HIT` against `sp < 24`.
2. **Translucency Cap & Shadow Skip**: Keep `for (int layer = 0; layer < 8 && r.i > 0.1f; ++layer)` in `RayTracing()` and skip shadow `HitTest()` on faint smoke (`alpha < 0.25f`). Removing this cap causes multi-second GPU TDR freezes when 180+ genuine 3D `Fume` tetrahedra overlap in front of the camera.
3. **Self-Intersection Nudge**: Keep `r.pos += 1e-3f * r.dir` in `RayTracing()` (world coordinates reach `±100`).
4. **Branch Structure**: Do not replace BVH4 child `if/else` branches with ternaries or interleave child fetches — regresses register pressure on Iris Xe.
