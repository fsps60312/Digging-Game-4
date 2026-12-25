# Unreleased Changes

Upcoming work planned for the next release after `v0.7.0`.

- [`CHANGELOG.md`](CHANGELOG.md): Running changelog notes awaiting promotion to the next SemVer 2.0.0 release folder.

## Planned Focus

- Native arbitrary-X, non-repeating seed-driven 3D background terrain (no wrapping/tiling) streamed through a bounded LRU chunk cache with fresh random startup seeds (`--seed` / `?seed=` overrideable for future save files).
- Bilinear sampling or higher-resolution close-range meadow biome textures to smooth faint nearest-neighbor texels.
