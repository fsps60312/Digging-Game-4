# Digging Game 4

Zero-external-dependency native **C++23 / OpenGL 4.3** 2.5D ray-traced mining game engine with precision double-precision physics, chunked terrain, genuine 3D particles (`Gravel` & `Fume`), and a compact 64-byte FP16 SoA BVH4 compute-shader ray tracer.

Current version: **SemVer 2.0.0** in [`VERSION`](VERSION) (`v0.7.0`). See [`docs/versions/`](docs/versions/README.md) for per-version release notes, separated changelogs, and development render galleries (`failed/`, `iterations/`, `passed/`). Generate an integrated changelog anytime with `make changelog` (writes `build/make/CHANGELOG.md`).

## Architecture Highlights

- **Zero external libraries**: Pure C++23 + OS/GPU system APIs only (`Win32/WGL` on Windows, `X11/GLX` on Linux/WSL). Replaces GLFW, GLEW, GLM, and SOIL with small, clean internal modules.
- **Reusable static libraries** (ready for standalone asset viewers):
  - `dg4_core`: math, AABB, conservative FP16 packing, deterministic RNG, self-contained PNG decoder, Wavefront OBJ/MTL loader, mesh primitives
  - `dg4_render_cpu`: instance-based SBVH/SAH -> 64B FP16 BVH4 builder + `RenderScene`
  - `dg4_sim`: 4-phase adaptive rigid-body physics, 16x16 chunked `WorldGrid`, articulated 3D `Pod` (`Body`, `Propeller`, 50-blade iris `Drill`, dual sprung `Tracks`), genuine 3D `Gravel` & translucent `Fume`
  - `dg4_platform`: Win32/WGL & X11/GLX native OpenGL 4.3 Core window + input
  - `dg4_render_gl`: minimal OpenGL 4.3 Core loader, shader loader, compute ray tracer + fullscreen blit

## Live Web Preview & Blogspot Post

Play directly in your browser (WebGPU primary + automatic WebGL 2 fallback, desktop & mobile):
**https://fsps60312.github.io/Digging-Game-4/web/**

- **Standalone page**: [`web/index.html`](web/index.html) (local preview: `python3 -m http.server 8000`, open `http://localhost:8000/web/`)
- **Blogspot snippet**: [`web/blogspot-post.html`](web/blogspot-post.html) (paste into Blogger **HTML view**; streams the 16 block PNGs & 5 3D station models from GitHub Pages with automatic `raw.githubusercontent.com` fallback)
- **Developer ideas & code map**: [`www/index.html`](www/index.html) (also published at [fsps60312.github.io/Digging-Game-4/www](https://fsps60312.github.io/Digging-Game-4/www/); entries live in [`docs/developer/ideas/`](docs/developer/ideas/README.md))
- **Developer website build & verification**: `node www/build.js && node www/test_verify.js`
- **Rebuild & verify**: `node web/build.js && node web/test_verify.js`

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
- **`[` / `]`** — Rewind / fast-forward time of day
- **`P`** — Pause / resume day-night cycle
- **`F8`** — Cycle Pod livery (web / asset viewer)
- **`?` / `/`** — Toggle help overlay
- **`Esc`** — Close help / Quit
