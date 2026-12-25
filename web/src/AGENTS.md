---
description: Modular JavaScript source files concatenated by web/build.js into web/index.html and web/blogspot-post.html.
---

# `web/src/` — Web Port Modules

Concatenated in numeric order by [`../build.js`](../build.js). Never hand-edit the generated HTML bundles; run `node web/build.js && node web/test_verify.js` after any change here.

## Modules

- `01-math-and-assets.js`: Vector/matrix math, RNG, PNG/OBJ/MTL asset loader, GitHub Pages + `raw.githubusercontent.com` fallback.
- `02-bvh.js`: WebGL 2 BVH2 and WebGPU 64-byte FP16 BVH4 builders.
- `03-sky.js`: Procedural sky, 4-layer far landscape, day/night cycle, cute 3D sun, delayed reactions, and distant sky spectacles (parity with `src/render/sky_model.cpp`).
- `04-physics-and-world.js`: Adaptive rigid-body physics, dual sprung tracks, partial-block digging, DG2 world generator, and stations.
- `05-renderer-webgl2.js`: WebGL 2 fragment ray tracer (`precision highp sampler2D;`, upright `cross(dx, u_view)`).
- `06-renderer-webgpu.js`: WebGPU WGSL compute ray tracer (upright `cross(dx, u.view)`).
- `07-app.js`: Bootstrap, DOM/touch controls, `DG4_VERSION` HUD display, and main loop.

Keep pure ASCII inside strings where possible; `web/build.js` escapes non-ASCII characters for Blogspot `CDATA` safety.
