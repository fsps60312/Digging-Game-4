---
name: create-asset-viewer
description: >-
  Use this skill when creating a standalone asset viewer executable (such as a 3D OBJ
  model viewer, articulated Pod viewer, block/ore viewer, or texture viewer) that
  reuses Digging Game 4's core, platform, and ray-tracing static libraries.
---

# Creating a Standalone Asset Viewer

Digging Game 4 is intentionally factored into reusable static libraries so viewers share the exact same zero-dependency loaders, OpenGL 4.3 ray tracer, and windowing layer without pulling in unnecessary game code.

## 1. Choose Minimal Library Dependencies

- **OBJ / Texture / Block Viewer**: link `dg4_render_gl` (transitively pulls `dg4_render_cpu`, `dg4_platform`, `dg4_core`). No `dg4_sim` needed.
- **Pod / Track / Drill / Particle Viewer**: link `dg4_sim` + `dg4_render_gl`.

## 2. Create Viewer Source

Place viewer entry points under `src/tools/<viewer_name>/main.cpp` (or `tools/<viewer_name>.cpp`) and follow the standard bootstrap pattern:

1. Call `dg4::ResolveProjectPaths(argv[0], ...)` to auto-locate `shaders/` and `assets/`.
2. Call `dg4::log::Init(log_path)` and `dg4::log::InstallCrashHandlers()`.
3. Create `dg4::PlatformWindow`, call `dg4::gl::LoadGL43()`, `dg4::gl::EnableDebugLogging()`, `dg4::gl::PrintDeviceInfo()`.
4. Initialize `dg4::RaytracerRenderer` and `dg4::RenderScene`.
5. Implement an orbit/turntable camera (modifying `scene.Camera()`) plus key toggles (e.g., wireframe/lighting/fold-state/MTL toggle).
6. Each frame: call `scene.BeginFrame()`, emit target asset triangles + studio point lights, call `renderer.Render(scene, seed)` and `window.SwapBuffers()`.

## 3. Register in Both Build Systems

1. **`CMakeLists.txt`**: Add `add_executable(<viewer_name> ...)`, link required `dg4_*` libs, apply `/W4 /MP` (MSVC) and `-Wall -Wextra -Wpedantic` (GCC/Clang), and set `VS_DEBUGGER_WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"`.
2. **`Makefile`**: Add object variables, binary target under `$(BUILD_DIR)/<viewer_name>`, and add it to the `all:` or a `viewers:` target.

## 4. Verification

1. Run `make -j4 && make test` in WSL to verify the new viewer compiles and links cleanly with zero warnings alongside `digging_game` and `dg4_tests`.
2. Smoke-test `--help` or path resolution in WSL before Windows preview.
