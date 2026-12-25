# Digging Game 4 — `v0.4.0`

**Release Date**: 2026-12-24  
**Commit Range**: `b712643`..`47dcbca`  
**Git Tag**: `v0.4.0` (`47dcbca`)  
**Changelog**: [`CHANGELOG.md`](CHANGELOG.md)  
**Gallery**: [`gallery/README.md`](gallery/README.md) (4 failed, 3 iterations, 7 passed)

## Overview

Ported **Digging Game 2**'s depth-stratified 16-block world generator and all 5 iconic 3D surface stations with MTL materials and 3D chimney smoke, and added a zero-dependency PNG encoder + CPU BVH4 ray tracer for headless visual self-verification via `asset_viewer`.

## Highlights

- Depth-stratified 16-block world generation (`Soil`, `Coal`, `Sulfur`, `Copper`, `Iron`, `Crystal`, `Jadeite`, `Silver`, `Gold`, `Emerald`, `Ruby`, `Sapphire`, `Diamond`, `Lava`, `Rock`, `Ground`), ~20% caves, and station `Ground` foundations.
- All 5 3D surface stations (`GasStation`, `OreProcessingZone`, `MaintenancePlant`, `UpgradePlant`, `GroceryStore`) with MTL materials, XY culling, and 3D chimney smoke.
- Zero-dependency PNG encoder (`src/assets/png_encoder.cpp`), headless `CpuRaytracer` BVH4 renderer (`src/render/cpu_raytracer.cpp`), and `--render-png` / `--views` CLI export in `asset_viewer`.
