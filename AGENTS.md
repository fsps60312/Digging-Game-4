---
description: Root architecture, zero-dependency rules, build/test workflow, and invariants for Digging Game 4.
---

# Digging Game 4 — AI Reference Guide

Native **C++23 / OpenGL 4.3 Core** 2.5D ray-traced mining game engine succeeding `CSRT` and targeting full `Digging-Game-2` gameplay extensibility.

## Non-Negotiable Constraints

1. **Zero external libraries**: Use only the C++23 standard library + OS/GPU system APIs (`opengl32`/`gdi32`/`user32` on Windows; `GL`/`X11`/`dl`/`pthread` on Linux). Never re-introduce GLFW, GLEW, GLM, SOIL, Assimp, or ImGui.
2. **Dual-platform parity**: Windows (Visual Studio 2026 / CMake / Win32+WGL) is used for interactive preview; WSL/Linux (`Makefile` / `g++` / X11+GLX) is used for AI build & headless self-verification. Keep **both** `CMakeLists.txt` and `Makefile` updated when adding/removing `.cpp` files.
3. **Genuine 3D particles**: `Gravel` and `Fume` MUST remain genuine 3D ray-traced meshes (never 2D billboard hacks).
4. **Precision adaptive physics**: Preserve CSRT's double-precision 4-phase synchronized substep loop (`ResetForces -> ComputeForces -> GetMaxSafeDt -> UpdateVelocity -> UpdatePosition`).
5. **No global mutable singletons** in simulation/render code (except the thread-safe `dg4::log` sink).

## Static Library Dependency DAG (Reusable for Asset Viewers)

```text
dg4_core (core/, assets/)                   [zero OS/GL deps]
   ├── dg4_render_cpu (bvh_builder, render_scene) [zero GL deps]
   │      ├── dg4_sim (physics/, world/)    [zero GL/window deps]
   │      └── dg4_render_gl (gl_loader, shader, raytracer_renderer)
   └── dg4_platform (window_win32 / window_x11)
```

- `digging_game`: links `dg4_sim` + `dg4_render_gl` (+ transitive deps).
- `dg4_tests`: links `dg4_sim` + `dg4_render_cpu` + `dg4_core` (100% headless).
- Future asset viewers: link `dg4_core` + `dg4_platform` + `dg4_render_gl` (plus `dg4_sim` if inspecting articulated pod/world components).

## Quick Verification Commands

- **WSL build + headless tests**: `make -j4 && make test`
- **Integrated changelog**: `make changelog` (generates `build/make/CHANGELOG.md` from `docs/versions/*/CHANGELOG.md`)
- **Web build + verify**: `node web/build.js && node web/test_verify.js`
- **Windows build**: `cmake -B build -DCMAKE_BUILD_TYPE=Release && cmake --build build --config Release` (or open folder in Visual Studio 2026 using `x64-Release`).
- **Windows runtime diagnostics**: Inspect `digging_game.log` at the repository root (`[BOOT]`, `[WIN32]`, `[WGL]`, `[GL]`, `[SHADER]`, `[ASSET]`, `[STALL]`, `[PERF]`, `[CRASH]`).

## Versioning, Docs & Skills

- **SemVer 2.0.0 single source of truth**: root [`VERSION`](VERSION) (`dg4::EngineVersion()`, `--version`/`-v`, CMake, Makefile, `web/build.js`).
- **Per-version changelogs & galleries**: [`docs/versions/`](docs/versions/README.md) (`failed/`, `iterations/`, `passed/`). Do not commit an ever-growing root `CHANGELOG.md`.
- Every directory (excluding `.git`, `.vs`, `build`, `out`) must contain `README.md`, `AGENTS.md`, or `SKILL.md` (enforced by `tests/test_version.cpp`).
- On-demand procedures live in `.agents/skills/`:
  - `wsl-verify-and-windows-debug`
  - `raytracer-shader-and-bvh`
  - `create-asset-viewer`
  - `add-block-or-gameplay-feature`
  - `versioning-and-gallery`
  - `record-demo-video`
