# Digging Game 4 (`web/`) — WebGPU / WebGL 2 Port & Blogspot Notes

Standalone zero-dependency browser port of **Digging Game 4** (playable mining pod, 16 textured DG2 blocks, 5 multi-MTL 3D stations, procedural sky & 4-layer far landscape, animated day/night cycle, soil back wall, genuine 3D `Gravel` & `Fume`), modeled on `CSRT/web` and `Digging-Game-2/web`.

## Workflow & Commands

**Never hand-edit `web/index.html` or `web/blogspot-post.html`.** They are generated artifacts.

```bash
node web/build.js          # rebuild web/index.html and web/blogspot-post.html
node web/test_verify.js    # run syntax, Blogspot ASCII/CDATA, asset, OBJ, livery, DG2 gen, sky & physics checks
python3 -m http.server 8000 --directory .
# Open http://localhost:8000/web/
```

## Module Map (`web/src/`)

| File | Responsibility |
| :--- | :--- |
| `01-math-and-assets.js` | Vector/matrix math, conservative FP16 packing, `SplitMix64` RNG, `MaterialManager`, `Triangle`, `parseMtlText`/`parseObjModel` (with Blender white-`Ka` fix), procedural 256×256 Pod liveries, `BlockAtlas` (200×200 4×4 fallback + live PNG tile swap), throttled multi-host `AssetLoader` |
| `02-bvh.js` | Binned SAH BVH2 builder + top-down collapse into **64B conservative FP16 SoA `BVH4Node`**, 36B `TriangleGeom`, 80B `TriangleAttr` (exact native binary ABI) |
| `03-sky.js` | Exact JS port of `src/render/sky_model.cpp` (11 keyframe palettes, sun/moon arcs, `night`, `surface_y`, `cloud_time`) |
| `04-physics-and-world.js` | Full-perimeter 2D collision solvers (`intersectCircleAabb`, `intersectRoundedTopBodyAabb`), `DiggingGame2WorldGenerator`, chunked `WorldGrid` (UV peeling), genuine 3D `GravelSystem` & `FumeSystem`, articulated round-roof `Pod`, `CameraController`, `World` (5 stations + chimney smoke + day/night clock) |
| `05-renderer-webgl2.js` | WebGL 2 fragment-shader ray tracer (`precision highp sampler2D;`, BVH2, smooth normals, 8-layer translucency, procedural sky + 4-layer landscape + analytic ground & soil back wall) |
| `06-renderer-webgpu.js` | WebGPU `@compute @workgroup_size(8, 8)` ray tracer (64B FP16 BVH4, 36B geom, 80B attr, full sky/landscape/ground/soil-wall parity, live atlas/livery uploads) |
| `07-app.js` | Browser bootstrap, live `WebGPU`/`WebGL2` switcher, `Scale`/`Livery`/`Time` controls, mobile multi-touch overlay, keyboard bindings, `?` help drawer |

## Asset Hosting Strategy (GitHub Pages + Raw Fallback)

Assets are **not** duplicated or base64-inlined into HTML (`web/index.html` and `web/blogspot-post.html` stay ~197 KB each). The 16 block PNGs (`assets/textures/blocks/*.png`) and 5 3D stations (`assets/models/*/*.{obj,mtl}`) load directly from:

- **`web/index.html`**:
  1. `../assets/` (local server / repo-relative)
  2. `https://fsps60312.github.io/Digging-Game-4/assets/` (GitHub Pages / Fastly CDN)
  3. `https://raw.githubusercontent.com/fsps60312/Digging-Game-4/main/assets/`
- **`web/blogspot-post.html`**:
  1. `https://fsps60312.github.io/Digging-Game-4/assets/`
  2. `https://raw.githubusercontent.com/fsps60312/Digging-Game-4/main/assets/`
- Override anytime via `?assets=https://.../` or `window.DG4_ASSET_BASE_URL`.
- `AssetLoader` enforces **max 6 concurrent requests** with **4 exponential-backoff retries** (`300/700/1500/3000ms`), cycling fallback hosts on retry.

## Blogspot (`blogspot.com`) & Mobile GPU Invariants

1. **Pure 7-bit ASCII inside `<script>`**: `web/build.js` (`compactJs`) escapes every character `> 0x7F` to `\uXXXX` so Blogger never converts Unicode characters into HTML entities inside `<script>`.
2. **Keep `//<![CDATA[ ... //]]>`** around `<script>` in `web/blogspot-post.html`.
3. **Scoped CSS**: All styles stay under `#dg4-root` / `#dg4-*` / `.dg4-*`.
4. **Publishing**: Paste `web/blogspot-post.html` into Blogger's **HTML view** and do **not** switch back to Compose view.
5. **Mobile WebGL2 precision**: Always keep `precision highp sampler2D;` in `GL_FS_SRC` so Adreno/Mali/Apple GPUs do not truncate `RGBA32F` `texelFetch()` reads.
6. **Ray self-intersection nudge**: Keep `1e-3` nudges and `MISS_T = 1e30` / `SafeInvDir` clamped at `1e-8 / 1e8`.
7. **Mobile touch & scroll**: Keep `touch-action: pan-y` on inline `#dg4-stage` / `#dg4-canvas` (switching to `touch-action: none` in `:fullscreen`), and `{ passive: false }` + `e.preventDefault()` on `.dg4-tbtn`.
