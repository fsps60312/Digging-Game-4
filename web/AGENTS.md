---
description: Dual WebGPU/WebGL2 browser preview and Blogspot HTML post block rules under web/.
---

# `web/` — Web Preview & Blogspot Post Block

- **Never hand-edit `web/index.html` or `web/blogspot-post.html`.** Edit `web/src/01..07*.js` or `web/build.js`, then run:
  - `node web/build.js`
  - `node web/test_verify.js`
- See [NOTES.md](NOTES.md) for the full module map, GitHub asset hosting fallback (`fsps60312.github.io/Digging-Game-4/assets/` → `raw.githubusercontent.com`), Blogspot 7-bit ASCII / `CDATA` requirements, and mobile WebGL2/touch invariants.
- Keep `web/src/03-sky.js`, `05-renderer-webgl2.js`, and `06-renderer-webgpu.js` synchronized with `src/render/sky_model.cpp` and `shaders/raytrace.comp`.
- Keep zero external npm/CDN dependencies and never inline `assets/` as base64 into the Blogspot HTML snippet.
