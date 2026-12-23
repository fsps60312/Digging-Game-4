---
description: Texture conventions and loader constraints for assets/textures/.
---

# `assets/textures/` — 2D Texture Assets

- Store textures as **lossless PNG** so they decode directly with `src/assets/png_decoder.cpp` (zero external image libs).
- Textures are loaded top-to-bottom RGBA8 and packed into `RenderScene`'s flattened RGBA32F GPU texture atlas (`binding = 2`).
- Subdirectories:
  - `blocks/`: `50×50` terrain & ore block face textures.
- Future subdirectories (e.g., `stations/`, `hud/`, `sky/`) should follow the same lossless PNG convention.
