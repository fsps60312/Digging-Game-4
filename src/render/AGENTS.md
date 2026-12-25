---
description: Split CPU BVH4/RenderScene and OpenGL 4.3 Compute Ray Tracer architecture in src/render/.
---

# `src/render/` — BVH4 Builder, RenderScene & OpenGL 4.3 Ray Tracer

Intentionally split into two libraries so headless tests and CPU tools never link OpenGL:

## 1. `dg4_render_cpu` (Zero OpenGL / Window Dependencies)

- `bvh_builder.{hpp,cpp}`: Instance-based `BVHBuilder` (reusable scratch buffers, zero globals) building a 32B binary SBVH/SAH tree and collapsing it SAH-optimally into 64B conservative-FP16 SoA `BVH4NodeData` nodes. Includes `VerifyBVH2()`, `VerifyBVH4()`, and CPU reference `TraceRayBVH4()` for headless parity testing.
- `cpu_raytracer.{hpp,cpp}`: Multi-threaded headless CPU software BVH4 ray tracer (`CpuRaytracer`) mirroring `shaders/raytrace.comp` (smooth normals, textures, Blinn-Phong lighting, hard shadows, 8-layer translucency + opaque fallback, optional `2×2` SSAA) for GPU-free PNG self-verification.
- `hud_overlay.{hpp,cpp}`: Zero-dependency CPU RGBA8 panel + 5x7 ASCII bitmap font rasterizer (`HudOverlay`) for crisp on-screen HUD overlays (such as the `?` help card), composited during the fullscreen blit pass.
- `sky_model.{hpp,cpp}`: Zero-GL lean miss-shader backdrop (6,371 km curved ocean cylinder + 1 AU Cute Sun / sky events / sky dome + day/night palettes + `sky::TerrainHeight` helper for CPU mesh baking). All 3D terrain, meadow shelf, and recessed soil back wall geometry are genuine BVH4 triangles built by `FarLandscapeMesh` (`src/world/terrain/far_landscape_mesh.{hpp,cpp}`). Mirrored in `shaders/raytrace.comp`.
- `render_scene.{hpp,cpp}`: Owns persistent `Material` table, flattened RGBA32F texture atlas (`LoadTexture()` via `png_decoder`), per-frame `triangles`, `lights`, `CameraState`, persistent `SkyState`, and `PackGpuBuffers()`.

## 2. `dg4_render_gl` (OpenGL 4.3 Core Backend)

- `camera_controller.{hpp,cpp}`: Shared smooth follow camera with velocity lookahead, dynamic Z distance (`UpdateFollow`), manual offset (`T/G/F/H/R/Y`), FoV (`Z/X`), and reset (`F1`) — reused by `digging_game` and `physics_visualizer`.
- `gl_loader.{hpp,cpp}`: Zero-GLEW dynamic loader resolving only required GL 4.3 Core symbols (`dg4::gl::*`) via `wglGetProcAddress`/`opengl32.dll` (Win32) or `glXGetProcAddressARB`/`dlsym` (Linux), plus `GL_KHR_debug` callback, `PrintDeviceInfo()`, and `CheckErrors()`.
- `shader.{hpp,cpp}`: RAII `ShaderProgram` for compute and graphics pipelines with full compile/link log diagnostics.
- `raytracer_renderer.{hpp,cpp}`: RAII SSBO/texture/VAO management, persistent CPU staging vectors (zero per-frame heap churn), compute dispatch, fullscreen triangle blit, and resize support.

## Strict ABI & Performance Invariants

- Struct sizes enforced by `static_assert` MUST stay synchronized with `shaders/raytrace.comp`:
  - `TriangleGeomData` = 36 B (`binding = 0`)
  - `GpuMaterialData` = 64 B (`binding = 1`)
  - `BVH4NodeData` = 64 B (`binding = 4`)
  - `TriangleAttrData` = 80 B (`binding = 5`, carries UVs, `material_id`, `alpha_scale`, and optional smooth per-vertex normals `n0..n2` with `n0.w` active flag)
- Only re-upload the texture SSBO (`binding = 2`) when `scene.TextureVersion()` changes.
- Reusing `dg4_render_gl` + `dg4_platform` + `dg4_core` is the intended foundation for future standalone asset viewers.
