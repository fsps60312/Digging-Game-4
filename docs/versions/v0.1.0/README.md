# Digging Game 4 — `v0.1.0`

**Release Date**: 2026-12-23  
**Commit Range**: `e996068`..`af351df`  
**Git Tag**: `v0.1.0` (`af351df`)  
**Changelog**: [`CHANGELOG.md`](CHANGELOG.md)

## Overview

Initial foundation of **Digging Game 4**: a zero-external-dependency native C++/OpenGL 4.3 Core 2.5D ray-traced mining engine replacing GLFW, GLEW, GLM, and SOIL with clean internal static libraries (`dg4_core`, `dg4_render_cpu`, `dg4_sim`, `dg4_platform`, `dg4_render_gl`).

## Highlights

- Compact 64-byte FP16 SoA BVH4 compute-shader ray tracer (`shaders/raytrace.comp`) with conservative FP16 bounds.
- Double-precision 4-phase synchronized adaptive rigid-body physics preserving CSRT's substep loop.
- Chunked terrain grid, articulated 3D Pod, and genuine 3D `Gravel` & translucent `Fume` particle meshes.
- File/console diagnostic logger (`digging_game.log`), crash handlers, Win32 QuickEdit freeze guard, VSync default, TDR translucency fixes, and stall breakdown logging.
- Hierarchical `AGENTS.md` docs for every directory level and workspace AI skills.

## Gallery

*(No PNG verification renders — headless PNG export was introduced in `v0.4.0`.)*
