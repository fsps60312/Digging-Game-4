## [0.8.0] - 2026-12-26

### Added
- Native C++23 WebAssembly reactor (`src/apps/web_wasm/wasm_bridge.cpp`, `make wasm`) compiled via `wasi-sdk` `clang++ 19.1.5` (`--target=wasm32-wasi -std=c++23 -Oz -fno-exceptions -fno-rtti -flto`), replacing handwritten JS physics, world, sky, livery, OBJ-loader, and BVH2/BVH4 implementations with zero-copy `wasm.memory.buffer` views in `web/src/01-wasm-world.js` (`40b5f12`).
- In-memory OBJ/MTL loading (`LoadObjFromMemory`, `StaticProp::LoadFromMemory`, `World::LoadStationFromMemory`) and `RenderScene::FindTexture` with minimal `#ifdef __wasm__` guards in `log.cpp`, `png_decoder.cpp`, and `far_landscape_mesh.cpp` (zero native behavior change) (`40b5f12`).
- Native arbitrary-X, non-repeating seed-driven 3D background terrain (6 landforms: plains, plateaus, hills, mountains, beaches, bays; 64-bit coordinate-safe hashing) with bounded LRU chunk cache (`18` reusable texture slots) (`df1c0cb`).
- Random 64-bit startup world seed per launch (`--seed <uint64>` in `digging_game`, `?seed=<uint>` in Web) persisted in `World::WorldSeed()` / `world.worldSeed` (`df1c0cb`).
- Seed-refresh option and Far-X aerial verification scenarios (`scene-far-x-aerial` at `x = +120,000`, `scene-far-x-negative` at `x = -85,000`) in `asset_viewer`, bringing the catalog to **43** verified entries (`001d171`).
- Bilinear filtering for terrain and Pod livery textures and zero-extra-ray sub-pixel jitter antialiasing (`00031b2`).
- Screen-consistent virtual sun position (`sky::ComputeVirtualSunPosition`) for natural visible Cute Sun head tracking (`2dc1d52`).
- Viewport-anchored random sky spectacles (`anchor_x`) with cancellation-free ray math `(o.x - hx) + d.x * t` in `EvalSkyEvent` across CPU, OpenGL 4.3, WebGL 2, and WebGPU (`2f40042`).
- Deterministic GLSL 4.30 → GLSL ES 3.00 & WGSL sky compiler and `deflate-raw` WASM embedder in `web/tools/cpp2js.js`, plus strict WGSL static validator and maintenance-surface budget assertions in `web/test_verify.js` (`50cf694`, `9e2d162`, `40b5f12`).
- Device-agnostic performance regression benchmark suite across C++ (`tests/test_perf_budget.cpp`) and Web (`web/test_verify.js`) (`06bcab2`).
- Independent `www/` developer ideas website (`722b8ba`).

### Changed
- Deleted obsolete handwritten JS engine modules (`web/src/01-math-and-assets.js`, `02-bvh.js`, `03-sky.js`, `04-physics-and-world.js`), cutting JS + `cpp2js.js` maintenance surface by **69.1%** (`283.5 KB` → `87.5 KB`; `106.1 KB` including `wasm_bridge.cpp`) (`9e2d162`, `40b5f12`).
- Updated `www/ideas.json` and `www/index.html` links to reflect the WebAssembly host (`web/src/01-wasm-world.js`) (`40b5f12`).

### Performance
- Optimized `FarLandscapeMesh` chunk baking (**~60× faster startup**; 10-chunk init ~`63–107 ms` native C++, ~`320–540 ms` WebAssembly) (`001d171`, `40b5f12`).
- Eliminated per-frame JS material repacking and switched WebGL 2 / WebGPU uploads to zero-copy views over `wasm.memory.buffer` (`40b5f12`).

### Fixed
- Fixed green-tinted textured blocks in WebGL 2 / WebGPU web previews by emitting neutral white `(1, 1, 1)` diffuse (`(0.5, 0.5, 0.5)` ambient) for textured materials and `0.52` gray for `soil_back_wall` in `wasm_bridge.cpp`, with an automated regression check in `web/test_verify.js` (`9d46a9b`).
- Fixed floating-point cancellation for distant sky events at large `|x|` coordinates (`x = ±120,000`) (`2f40042`).
