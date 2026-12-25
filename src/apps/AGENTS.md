---
description: Standalone executable applications (digging_game, asset_viewer, physics_visualizer) in src/apps/.
---

# `src/apps/` — Executable Applications

Each subdirectory under `src/apps/` defines a standalone executable reusing Digging Game 4's static libraries (`dg4_core`, `dg4_platform`, `dg4_render_gl`, `dg4_sim`, `dg4_scenarios`). Keep apps strictly isolated with zero cross-app `#include`s.

## Subdirectories

- `digging_game/`: Main Digging Game 4 executable (`main.cpp`, `game_app.{hpp,cpp}`).
- `asset_viewer/`: Standalone 3D ray-traced asset & verification scenario viewer (`--headless` verification + PNG export).
- `physics_visualizer/`: Interactive 3D ray-traced physics scenario visualizer + `--headless` CLI test runner (owns `scenarios/`).

See `.agents/skills/create-asset-viewer/SKILL.md` when adding new viewers (e.g., OBJ model viewer, Pod inspector, block/texture viewer).
