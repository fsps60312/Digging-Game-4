---
description: Index of on-demand AI skills under .agents/skills/.
---

# `.agents/skills/` — Workspace Skills Index

Each subdirectory holds a `SKILL.md` documenting a focused procedure for Digging Game 4:

- `wsl-verify-and-windows-debug`: Headless WSL build/test verification and Windows `digging_game.log` diagnostics.
- `raytracer-shader-and-bvh`: Modifying `shaders/raytrace.comp`, `BVHBuilder`, `RenderScene` SSBO ABI, and lighting/translucency.
- `create-asset-viewer`: Building standalone asset viewer executables reusing `dg4_*` static libraries.
- `add-block-or-gameplay-feature`: Adding terrain blocks/ores, `PodStats` upgrades, DG2 gameplay mechanics, and genuine 3D particles.
- `versioning-and-gallery`: Bumping SemVer 2.0.0 `VERSION`, updating per-version changelogs, archiving `failed/` + `iterations/` + `passed/` galleries, and maintaining directory docs.
- `record-demo-video`: Recording headless MP4 showcase videos and running closed-loop AI demos across `game`, `physics`, and `asset` modes via `dg4_agent` and `tools/record_demo.py`.
