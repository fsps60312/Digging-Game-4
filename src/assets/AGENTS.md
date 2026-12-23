---
description: Zero-dependency PNG decoder, OBJ/MTL loader, and mesh primitive invariants in src/assets/.
---

# `src/assets/` — Asset Decoders & Mesh Primitives

Part of `dg4_core` (zero OpenGL or window dependencies; shared by game, tests, and future asset viewers).

## Components

- `png_decoder.{hpp,cpp}`: Self-contained RFC 2083 + RFC 1950/1951 PNG/zlib/DEFLATE decoder producing top-to-bottom RGBA8 (`ImageRgba8`). Supports bit depths 1/2/4/8/16, color types 0/2/3/4/6, `PLTE`, `tRNS`, and Adam7 interlacing.
- `png_encoder.{hpp,cpp}`: Self-contained lossless RGBA8 PNG writer using valid zlib stored DEFLATE blocks, IEEE CRC-32, and Adler-32 (pairs with `png_decoder` for round-trip verification and headless screenshot export).
- `obj_loader.{hpp,cpp}`: Wavefront `.obj` (+ optional `.mtl`) loader supporting negative indices, `v/vt/vn` variants, polygon fan triangulation, and V-axis UV flip (`1.0f - uv.y`) to match top-to-bottom PNG coordinates.
- `mesh_primitives.{hpp,cpp}`: `Triangle` (`v[3]`, `uv[3]`, `material_id`, `alpha_scale`), `MakeCubeTriangles()`, and `EmitTransformedTriangles()`.

## Critical Invariants

- **Exact `MakeCubeTriangles` face & winding order**:
  - `0..1`: Down (`-Y`), `2..3`: Front (`+Z`), `4..5`: Left (`-X`), `6..7`: Up (`+Y`), `8..9`: Right (`+X`), `10..11`: Back (`-Z`).
  - `WorldGrid::AppendBlockTriangles()` relies on these exact triangle indices and UV coordinates to apply front-vs-side materials and dig-progress UV peeling. Never reorder `MakeCubeTriangles` faces without updating `WorldGrid`.
- **CCW outward winding**: Ray-triangle intersection in `shaders/raytrace.comp` culls backfaces (`dot(e1, cross(dir, e2)) <= 1e-8`). Ensure all generated 3D meshes have outward CCW winding.
