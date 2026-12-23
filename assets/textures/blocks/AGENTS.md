---
description: Block and ore texture catalog and dimension invariants in assets/textures/blocks/.
---

# `assets/textures/blocks/` — Terrain & Ore Textures

## Contents

- 16 lossless `50×50` PNG textures ported from `CSRT` / `Digging-Game-2`:
  - Terrain: `Soil.png`, `Ground.png`, `Rock.png`, `Lava.png`
  - Ores & gems: `Coal.png`, `Copper.png`, `Iron.png`, `Silver.png`, `Gold.png`, `Sulfur.png`, `Crystal.png`, `Emerald.png`, `Ruby.png`, `Sapphire.png`, `Jadeite.png`, `Diamond.png`
- `The Map.txt`: Original Digging-Game-2 earthquake diamond-refill pattern (`余柏序BURNEY`), retained for future gameplay parity.

## Invariants

- Every block PNG MUST remain **`50×50`** and decodable by `LoadPngFile()` (verified automatically by `TestPngAndObjLoaders` in `tests/test_main.cpp`).
- Currently `WorldGrid::RegisterDefaultBlocks()` loads `Copper.png` (front face) and `Soil.png` (sides); remaining ore textures are ready for Phase 4 `BlockDef` strata registration.
