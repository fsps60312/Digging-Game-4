---
name: add-block-or-gameplay-feature
description: >-
  Use this skill when adding new terrain block/ore types, PodStats upgrades,
  Digging-Game-2 gameplay mechanics (fuel, hull damage, cargo, stations, day/night
  lighting), or genuine 3D visual effects to Digging Game 4.
---

# Adding Terrain, Pod, or Gameplay Features

## Architectural Rules

1. **Zero external dependencies**: No third-party JSON/audio/UI/physics libraries.
2. **Keep `dg4_sim` headless**: Simulation logic in `src/world/` and `src/physics/` must never include OpenGL or `platform/window.hpp`.
3. **Decoupled input**: New player actions go into `PodControlInput` (or a new semantic input struct in `src/world/`) and are mapped from `Key` inside `src/apps/digging_game/game_app.cpp`.
4. **Event-driven side effects**: Emit typed events into `WorldEvents` (`src/core/events.hpp`) from physics/digging; consume them in `World::Advance()` (for particles, cargo, score, damage, future audio).
5. **Genuine 3D visuals**: All particles and world objects must emit real 3D triangles into `RenderScene` (no 2D billboard hacks). Reuse persistent materials + `Triangle::alpha_scale` for fading translucency.

## Common Extension Recipes

### Adding a New Block / Ore Type
1. Ensure its `50×50` lossless PNG exists in `assets/textures/blocks/`.
2. Append a `BlockDef` in `WorldGrid::RegisterDefaultBlocks()` (`src/world/terrain/world_grid.cpp`) with `hardness`, `value`, `front_material_id`, and `side_material_id`.
3. Update the `WorldGrid::GeneratorFn` to spawn the new block ID at the desired depth range.
4. Keep `BlockDestroyedEvent` carrying `block_type` so inventory/economy systems react automatically.

### Adding a Pod Upgrade Parameter
1. Add the stat field with a sensible CSRT-compatible default to `PodStats` (`src/world/pod/pod_controls.hpp`).
2. Read `stats_.<field>` inside `Pod`, `PodPropeller`, `PodDrill`, or `PodTracks`.
3. Never use `static` local variables inside pod physics methods.

### Verification Checklist
1. Add a deterministic headless test case to `tests/test_main.cpp` exercising the new mechanic over simulated frames.
2. Update both `CMakeLists.txt` and `Makefile` if any `.cpp` files were added.
3. Run `make -j4 && make test` in WSL and verify zero warnings and 100% pass.
