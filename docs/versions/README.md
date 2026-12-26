# Release History & Development Galleries

All releases follow [Semantic Versioning 2.0.0](https://semver.org/spec/v2.0.0.html). Each version keeps its own `README.md`, `CHANGELOG.md`, and (from `v0.4.0` onward) a unified `gallery/` containing `failed/`, `iterations/`, and `passed/` verification renders.

To generate a single integrated changelog on demand:

```bash
make changelog        # writes build/make/CHANGELOG.md
# or: python3 tools/generate_changelog.py --output build/CHANGELOG.md
```

## Releases

| Version | Date | Milestone Summary | Changelog | Gallery |
| :--- | :--- | :--- | :--- | :--- |
| [`unreleased`](unreleased/README.md) | TBD | Next planned work after `v0.9.1` | [CHANGELOG](unreleased/CHANGELOG.md) | — |
| [`v0.9.1`](v0.9.1/README.md) *(current)* | 2026-12-26 | In-place `BVHBuilder`, WASM `-O2`, WebGPU SLM short-stack, web log export/auto-scroll, battery-saver pause, `P`/`\` keys, title resolution | [CHANGELOG](v0.9.1/CHANGELOG.md) | *(perf & UX patch)* |
| [`v0.9.0`](v0.9.0/README.md) | 2026-12-26 | Headless MP4 `VideoRecorder` & multi-app `dg4_agent`, 3D boundary Danger Signs, 6-DOF smashable traffic cones, L-shaped guardrails | [CHANGELOG](v0.9.0/CHANGELOG.md) | [0 failed / 0 iter / 3 passed / 1 demo](v0.9.0/gallery/README.md) |
| [`v0.8.0`](v0.8.0/README.md) | 2026-12-26 | Native C++23 WebAssembly web engine, arbitrary-X terrain (~60× bake), bilinear/jitter RT, virtual sun & viewport events, perf benchmarks | [CHANGELOG](v0.8.0/CHANGELOG.md) | [0 failed / 0 iter / 4 passed](v0.8.0/gallery/README.md) |
| [`v0.7.0`](v0.7.0/README.md) | 2026-12-26 | Planetary 6,371 km curved ocean, symmetric 1 AU sun, BVH4 `FarLandscapeMesh` (~30× speedup), 17 viewer scenarios, `src/apps/` layout | [CHANGELOG](v0.7.0/CHANGELOG.md) | [5 failed / 6 iter / 10 passed](v0.7.0/gallery/README.md) |
| [`v0.6.0`](v0.6.0/README.md) | 2026-12-24 | Cute 3D sun (8 moods), `dir(pod - sun)` facing, reaction delays, Rocket / Fireworks / Meteor spectacles | [CHANGELOG](v0.6.0/CHANGELOG.md) | [7 failed / 0 iter / 7 passed](v0.6.0/gallery/README.md) |
| [`v0.5.0`](v0.5.0/README.md) | 2026-12-24 | Procedural sky, 4-layer far landscape, ground plane, soil back wall, 24h cycle, WebGPU/WebGL2 & Blogspot preview | [CHANGELOG](v0.5.0/CHANGELOG.md) | [3 failed / 2 iter / 5 passed](v0.5.0/gallery/README.md) |
| [`v0.4.0`](v0.4.0/README.md) | 2026-12-24 | DG2 16-block world gen, 5 3D surface stations + MTL + smoke, zero-dep PNG encoder & CPU BVH4 export | [CHANGELOG](v0.4.0/CHANGELOG.md) | [4 failed / 3 iter / 7 passed](v0.4.0/gallery/README.md) |
| [`v0.3.0`](v0.3.0/README.md) | 2026-12-24 | Standalone 3D `asset_viewer`, round-roof Pod, smooth vertex normals, shielded headlights, 3 liveries | [CHANGELOG](v0.3.0/CHANGELOG.md) | *(pre-PNG-export)* |
| [`v0.2.0`](v0.2.0/README.md) | 2026-12-24 | C++23 upgrade, full-perimeter 2D collision, `physics_visualizer`, 18 isolated scenarios, `?` help overlay | [CHANGELOG](v0.2.0/CHANGELOG.md) | *(pre-PNG-export)* |
| [`v0.1.0`](v0.1.0/README.md) | 2026-12-23 | Zero-dep C++/OpenGL 4.3 BVH4 ray tracer, adaptive physics, logging, TDR fixes, hierarchical `AGENTS.md` | [CHANGELOG](v0.1.0/CHANGELOG.md) | *(pre-PNG-export)* |
