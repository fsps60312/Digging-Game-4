# `web/tools/` — WebAssembly Embedder & GLSL/WGSL Sky Compiler

Contains the zero-dependency Node.js build compiler (`cpp2js.js`) invoked by `web/build.js` to emit `web/src/00-generated-from-cpp.js`.

## Files

- `cpp2js.js`: Pure Node.js (`fs`, `path`, `zlib`) build tool that:
  - Deflate-compresses (`level: 9`) and base64-encodes `build/wasm/dg4_engine.wasm` (compiled from native C++23 sources via `wasi-sdk` `clang++` 19.1.5, `make wasm`) into `DG4_WASM_DEFLATE_B64`.
  - Deterministically converts `shaders/raytrace.comp`'s `SkyPcg..SkyBackdrop` section from GLSL 4.30 to both mobile-safe GLSL ES 3.00 (`CPP_GLSL_ES3_SKY_SRC`) and WebGPU WGSL (`CPP_WGSL_SKY_SRC`).

## Guarantees

- Zero external dependencies.
- Byte-identical deterministic output across repeated runs.
- Pure 7-bit ASCII output (safe for Blogger / Blogspot `<script>` CDATA embedding).
