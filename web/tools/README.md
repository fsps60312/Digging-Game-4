# `web/tools/` — Deterministic C++/GLSL-to-JS/WGSL Compiler

Contains zero-dependency Node.js build tools that compile shared constants, tables, procedural math, sky/sun/event controllers, livery bakers, collision solvers, biome texture baking, and both WebGL 2 and WebGPU sky shaders directly from the native C++23 / GLSL 4.30 single sources of truth into `web/src/00-generated-from-cpp.js`.

## Files

- `cpp2js.js`: Deterministic C++ & GLSL -> JS / GLSL ES 3.00 / WGSL compiler (automatically invoked by `web/build.js`; also runnable standalone via `node web/tools/cpp2js.js`).
  - Extracts exact constants and tables from:
    - `src/core/constants.hpp` (`CPP_CONST`)
    - `src/world/terrain/world_generator.hpp` & `.cpp` (`CPP_CONST` world bounds, `CPP_BLOCK_CATALOG`, `CPP_WORLD_GEN_SPECS`)
    - `src/world/pod/pod_controls.hpp` (`CPP_POD_STATS`)
    - `src/world/pod/pod_livery.cpp` (`CPP_POD_LIVERIES`)
    - `src/render/sky_model.hpp` & `.cpp` (`CPP_SKY_CONSTANTS`, `CPP_SKY_KEYS`)
    - `src/world/terrain/far_landscape_mesh.hpp` & `.cpp` (`CPP_FAR_LANDSCAPE_CONST`)
  - Deterministically transpiles C++ logic (with exact 32-bit `Math.imul` / `>>> 0` unsigned semantics and 64-bit coordinate-safe hashing):
    - `src/render/sky_model.cpp` heightfield, sun orbit, day/night interpolation, sky events, and cute sun reaction controllers (`cppUpdateTimeOfDay`, `cppTriggerSkyEvent`, `cppUpdateSkyEvent`, `cppSyncSkyEventToSky`, `cppUpdateCuteSun`, `cppApplyCuteSunPreset`, `cppSkySurfaceFactor`).
    - `src/world/terrain/far_landscape_mesh.cpp` shelf and biome albedo bakers (`cppEvalShelfAlbedo`, `cppEvalTerrainBiomeAlbedo`).
    - `src/world/pod/pod_livery.cpp` procedural side/roof livery bakers (`cppGenerateSideLiveryTexture`, `cppGenerateRoofLiveryTexture`).
    - `src/physics/collision2d.cpp` full-perimeter collision solvers (`cppIntersectCircleAabb`, `cppIntersectRoundedTopBodyAabb`).
  - Deterministically converts `shaders/raytrace.comp`'s `SkyPcg..SkyBackdrop` section from GLSL 4.30 to both mobile-safe GLSL ES 3.00 (`CPP_GLSL_ES3_SKY_SRC`) and WebGPU WGSL (`CPP_WGSL_SKY_SRC`).

## Guarantees

- Zero external dependencies (pure Node.js `fs` and `path`).
- Byte-identical deterministic output across repeated runs.
- Pure 7-bit ASCII output (safe for Blogger / Blogspot `<script>` CDATA embedding).
