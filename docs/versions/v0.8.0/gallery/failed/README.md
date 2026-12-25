# `v0.8.0` Failed Renders

No failed PNG renders were archived in this release cycle.

## Automated Defect Caught & Fixed
- **WebAssembly green-tinted textured blocks (`9d46a9b`)**: Native `Material::diffuse` defaults to `(0.25, 0.87, 0.5)` (ignored by `shaders/raytrace.comp` and `cpu_raytracer.cpp` when textured), while WebGL 2 and WebGPU multiply `SampleMaterialTex(texId, tuv) * m1.xyz`. Fixed in `src/apps/web_wasm/wasm_bridge.cpp` by emitting neutral white `(1, 1, 1)` diffuse (`0.52` gray for `soil_back_wall`), with a regression check in `web/test_verify.js`.
