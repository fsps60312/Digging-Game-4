# Digging Game 4

Zero-external-dependency native **C++20 / OpenGL 4.3** 2.5D ray-traced mining game engine with precision double-precision physics, chunked terrain, genuine 3D particles (`Gravel` & `Fume`), and a compact 64-byte FP16 SoA BVH4 compute-shader ray tracer.

## Architecture Highlights

- **Zero external libraries**: Pure C++20 + OS/GPU system APIs only (`Win32/WGL` on Windows, `X11/GLX` on Linux/WSL). Replaces GLFW, GLEW, GLM, and SOIL with small, clean internal modules.
- **Reusable static libraries** (ready for standalone asset viewers):
  - `dg4_core`: math, AABB, conservative FP16 packing, deterministic RNG, self-contained PNG decoder, Wavefront OBJ/MTL loader, mesh primitives
  - `dg4_render_cpu`: instance-based SBVH/SAH -> 64B FP16 BVH4 builder + `RenderScene`
  - `dg4_sim`: 4-phase adaptive rigid-body physics, 16x16 chunked `WorldGrid`, articulated 3D `Pod` (`Body`, `Propeller`, 50-blade iris `Drill`, dual sprung `Tracks`), genuine 3D `Gravel` & translucent `Fume`
  - `dg4_platform`: Win32/WGL & X11/GLX native OpenGL 4.3 Core window + input
  - `dg4_render_gl`: minimal OpenGL 4.3 Core loader, shader loader, compute ray tracer + fullscreen blit

## Building

### Windows (CMake / Visual Studio)

```bash
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
```

Run `digging_game.exe` with the repository root as the working directory (so `shaders/` and `assets/` resolve cleanly).

### Linux / WSL (Makefile or CMake)

```bash
make -j4
make test
```

## Controls

- **`W` / `Up`** — Fly (propeller thrust)
- **`A` / `D` or `Left` / `Right`** — Drive, tilt, and dig left/right
- **`S` / `Down`** — Brake / dig down
- **`T` / `G` / `F` / `H` / `R` / `Y`** — Camera offset
- **`Z` / `X`** — Adjust FoV
- **`F1`** — Reset camera
- **`Esc`** — Quit
