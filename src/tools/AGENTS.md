---
description: Standalone developer tools and asset/physics visualizers in src/tools/.
---

# `src/tools/` — Standalone Visualizers & Developer Tools

Each subdirectory under `src/tools/` defines a standalone executable reusing Digging Game 4's static libraries (`dg4_core`, `dg4_platform`, `dg4_render_gl`, `dg4_sim`, `dg4_scenarios`).

## Subdirectories

- `asset_viewer/`: Standalone 3D ray-traced asset viewer (articulated Pod, OBJ models + MTL toggle, 16 textured 3D blocks & gallery, genuine 3D Gravel/Fume particles, `--headless` verification).
- `physics_visualizer/`: Interactive 3D ray-traced physics scenario visualizer + `--headless` CLI test runner.

See `.agents/skills/create-asset-viewer/SKILL.md` when adding new viewers (e.g., OBJ model viewer, Pod inspector, block/texture viewer).
