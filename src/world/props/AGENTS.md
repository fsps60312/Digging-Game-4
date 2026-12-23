---
description: Static 3D OBJ prop guidelines in src/world/props/.
---

# `src/world/props/` — 3D World Props & Surface Structures

## Components

- `static_prop.hpp`: `StaticProp` loads a Wavefront `.obj` mesh via `LoadObjFile()`, pre-transforms its triangles into world space once, and emits them directly into `RenderScene` each frame.

## Usage & Extension Notes

- Currently used for `assets/models/gas_station/GasStation.obj` placed at `(0, -4 * kBlockHeight, -1.5 * kBlockDepth)` rotated `+90°` around Y (matching CSRT).
- When adding interactive surface stations (`Gas Station`, `Ore Processing Zone`, `Maintenance Plant`, `Upgrade Plant`, `Grocery Store`), keep visual `StaticProp` geometry cleanly separated from station trigger AABBs and UI/gameplay logic.
