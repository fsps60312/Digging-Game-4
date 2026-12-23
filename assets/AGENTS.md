---
description: Asset layout, path resolution, and zero-dependency loader constraints for assets/.
---

# `assets/` — Game Assets

## Layout

- `assets/textures/blocks/` — `50x50` lossless PNG block/ore textures (from `CSRT` / `Digging-Game-2`).
- `assets/models/gas_station/` — Wavefront `.obj` + `.mtl` 3D surface station model.

## Path Resolution & Loading Rules

- Runtime binaries locate `assets/` via `dg4::ResolveProjectPaths()` (`src/core/paths.hpp`), which walks up parent directories from CWD and `argv[0]` looking for `shaders/raytrace.comp` and `assets/`.
- All images are decoded by our zero-dependency PNG decoder (`src/assets/png_decoder.cpp`) into top-to-bottom RGBA8 and packed into `RenderScene`'s flattened RGBA32F SSBO atlas.
- Prefer **PNG** for textures and **Wavefront OBJ (+ MTL)** for static 3D meshes so all assets remain loadable without external libraries and directly inspectable by future standalone asset viewers.
- Do not commit large binary archives (e.g., `.7z`, uncompressed `.wav` packs) into `assets/`.
