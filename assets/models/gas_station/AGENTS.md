---
description: GasStation 3D model metadata and world placement in assets/models/gas_station/.
---

# `assets/models/gas_station/` — Gas Station 3D Model

- Files: `GasStation.obj` (`278` triangles) and `GasStation.mtl`.
- Loaded by `World::InitRenderResources()` (`src/world/world.cpp`) via `StaticProp::LoadFromObj()` at `(0, -4 * kBlockHeight, -1.5 * kBlockDepth)` rotated `+90°` around `+Y` (matching `CSRT`).
- Currently rendered with material `0` (`default`, translucent teal `alpha = 0.5`) to match CSRT's visual baseline; pass `load_mtl = true` to `LoadObjFile()` when upgrading to full multi-material station rendering or inspecting in a model viewer.
- Verified on every test run by `TestPngAndObjLoaders` and `TestBvh4Parity` in `tests/test_main.cpp`.
