## [Unreleased]

### Added
- Native arbitrary-X, non-repeating seed-driven 3D background terrain (`1D` Voronoi-jittered coastal massifs + 64-bit coordinate-safe hashing) with zero periodic wrapping, streamed via a bounded LRU chunk cache (`16` reusable in-place procedural texture slots in C++, `24` cached chunks in Web).
- Random 64-bit startup world seed per launch (`--seed <uint64>` in `digging_game`, `?seed=<uint>` in Web) persisted in `World::WorldSeed()` / `world.worldSeed` for future save files.

### Planned
- Smooth close-range meadow and aerial biome texture sampling (bilinear filtering or higher-resolution tiled meadow detail).
