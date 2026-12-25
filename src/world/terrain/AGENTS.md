---
description: Chunked WorldGrid storage, BlockDef registry, and dig UV-peeling invariants in src/world/terrain/.
---

# `src/world/terrain/` — Chunked Terrain Grid

## Architecture (`block_types.hpp`, `world_generator.{hpp,cpp}`, `world_grid.{hpp,cpp}`)

- `block_types.hpp`: Defines `BlockType` (`Empty = 0`, `Soil = 1`, `Coal = 2`, ..., `Diamond = 13`, `Lava = 14`, `Rock = 15`, `Ground = 16`) and `BlockDef` (name, texture, materials, Digging Game 2 `hardness`, `value`, `solid`, `drillable`). `Soil` is ID `1` so custom physics scenario generators returning `1` remain drillable.
- `world_generator.{hpp,cpp}`: Faithful C++23 port of Digging Game 2's depth-stratified `Normal_Distribute` generator (`Width = 100` in `gx ∈ [-50, 49]`, `Height = 300` in `depth ∈ [0, 299]` below surface row `gy = -5`, 20% underground cave pockets, 5 surface station `Ground` foundations at `gx ∈ {-30, -15, 0, 15, 30}`, and indestructible `Ground` bedrock borders), driven by stateless SplitMix64 coordinate hashing for lazy chunk generation.
- `world_grid.{hpp,cpp}`: Implements `ICollisionWorld` (including `IsDrillable()`) using a lazy `std::unordered_map<ChunkCoord, Chunk>` of **`16×16` value-type `BlockCell` arrays** (zero per-block heap allocation), registering all 16 block PNGs from `assets/textures/blocks/`. Replace the default generator via `SetGenerator()` for custom physics test scenarios.
- `far_landscape_mesh.{hpp,cpp}`: Generates genuine 3D triangle meshes with baked procedural textures for the rear meadow shelf, native arbitrary-X non-repeating background 3D terrain (1D Voronoi-jittered coastal massifs + 64-bit coordinate-safe hashing keyed by `uint64_t` world seed, Sutherland-Hodgman clipped cleanly against the 6,371 km curved ocean surface with zero underwater triangles), and darkened 3×3 tiled recessed soil back wall behind underground caves. Streams 230 m wide chunks on demand through a bounded 16-slot LRU pool with reusable in-place procedural texture slots so GPU texture memory stays strictly constant at any world X.

## Invariants

- **Negative coordinates**: Always use `FloorDiv` / `FloorMod` (mathematical floor division, never C++ truncating `/` or `%`) when mapping cell `(gx, gy)` to `(cx, cy)` and `(lx, ly)`.
- **Dirty-cached chunk meshes**: Any mutation (`SetBlock`, `SetBlockDigState`, `DestroyBlock`, `RegisterDefaultBlocks`) MUST set `chunk.mesh_dirty = true`. Fully visible chunks reuse `cached_triangles`; boundary chunks emit only cells inside `[x_mn..x_mx] × [y_mn..y_mx]` to keep BVH triangle counts tight.
- **Dig UV peeling**: `AppendBlockTriangles()` depends directly on `MakeCubeTriangles()` face indices (`2..3` = front, `0..1` = down, etc.) so textures peel smoothly during `Down`/`Left`/`Right` digging.
- **Extensibility**: Add new ores/hazards by appending `BlockDef` entries (`hardness`, `value`, `front_texture`, `side_texture`, `solid`) without altering `BlockCell` size.
