# `v0.8.0` Intermediate Iterations

No intermediate PNG renders were archived in this release cycle.

## Architectural Iteration Summary
- **`9e2d162` (intermediate `cpp2js` milestone)**: Compiled WGSL sky, sky controllers, Pod liveries, and `collision2d.cpp` to JS, reducing JS + `cpp2js.js` from `283.5 KB` to `232.3 KB`.
- **`40b5f12` (superseded by full WebAssembly reactor)**: Compiled the entire native C++23 engine (`dg4_core` + `dg4_render_cpu` + `dg4_sim` + `camera_controller.cpp`) via `wasi-sdk` `clang++ 19.1.5` to `build/wasm/dg4_engine.wasm`, further reducing JS + `cpp2js.js` to **`87.5 KB`** (`106.1 KB` including `wasm_bridge.cpp`).
