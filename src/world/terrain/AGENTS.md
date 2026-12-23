---
description: Chunked WorldGrid storage, BlockDef registry, and dig UV-peeling invariants in src/world/terrain/.
---

# `src/world/terrain/` — Chunked Terrain Grid

## Architecture (`world_grid.{hpp,cpp}`)

- Implements `ICollisionWorld` using a lazy `std::unordered_map<ChunkCoord, Chunk>` of **`16×16` value-type `BlockCell` arrays** (zero per-block heap allocation).
- Default anchor is `(0, 0, -kBlockDepth / 2)` with `6.0 × 6.0 × 5.0` world units per block and `0.2` visual gap.
- Pluggable `GeneratorFn` defaults to CSRT's test arena (`y <= -5 || y >= 15 || x <= -15 || x >= 15 || (x in [-1..1] && y == 2)`). Replace via `SetGenerator()` for procedural Digging-Game-2 strata/ores.

## Invariants

- **Negative coordinates**: Always use `FloorDiv` / `FloorMod` (mathematical floor division, never C++ truncating `/` or `%`) when mapping cell `(gx, gy)` to `(cx, cy)` and `(lx, ly)`.
- **Dirty-cached chunk meshes**: Any mutation (`SetBlock`, `SetBlockDigState`, `DestroyBlock`, `RegisterDefaultBlocks`) MUST set `chunk.mesh_dirty = true`. Fully visible chunks reuse `cached_triangles`; boundary chunks emit only cells inside `[x_mn..x_mx] × [y_mn..y_mx]` to keep BVH triangle counts tight.
- **Dig UV peeling**: `AppendBlockTriangles()` depends directly on `MakeCubeTriangles()` face indices (`2..3` = front, `0..1` = down, etc.) so textures peel smoothly during `Down`/`Left`/`Right` digging.
- **Extensibility**: Add new ores/hazards by appending `BlockDef` entries (`hardness`, `value`, `front_texture`, `side_texture`, `solid`) without altering `BlockCell` size.
