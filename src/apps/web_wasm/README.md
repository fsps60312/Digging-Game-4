# `src/apps/web_wasm/` — WebAssembly Reactor Bridge

Provides the minimal C ABI reactor wrapper (`wasm_bridge.cpp`) that compiles the native **Digging Game 4** core, CPU ray-tracing scene/BVH builder, camera controller, and world simulation (`dg4_core` + `dg4_render_cpu` + `dg4_sim` + `camera_controller.cpp`) directly to WebAssembly via `wasi-sdk` (`wasm32-wasi`).

## Files

- `wasm_bridge.cpp`: Exported C ABI for lifecycle, input, zero-copy BVH2/BVH4/geometry/attribute/material buffers, flat frame state, procedural Pod liveries (256x256 RGBA8), 18-slot terrain biome textures (96x256 RGBA8), and verification probes.
- `README.md`: This directory guide.
