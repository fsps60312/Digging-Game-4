## [0.7.0] - 2026-12-26

### Added
- Planetary-scale curved ocean cylinder (`R_earth = 6,371 km`) and deterministic 3D coastal mountain terrain with twin snow-capped alpine massifs (`x ≈ ±235`), modest central headland (`x ≈ -6`), and coastal sunrise/sunset bays (`x ≈ ±117`, `az = ±14.2°`) (`76abee9`, `6337ca3`).
- `FarLandscapeMesh` (`src/world/terrain/far_landscape_mesh.{hpp,cpp}`): 8 frustum-culled BVH4 X-chunks covering `x ∈ [-920, +920]`, `z ∈ [-2.5, -1050]` with smooth vertex normals, baked `512×256` procedural biome/meadow/surf-foam texture, exact Sutherland-Hodgman shoreline clipping against `sea_y(z)`, and `18×18 m` darkened `Soil.png` cave back-wall quads (mirrored in `web/src/04-physics-and-world.js`) (`ffe6bfc`).
- 17 built-in historical & current verification scenarios (`v0.5` Sky/World, `v0.6` Cute Sun & Sky Spectacles, `v0.7` Curved Ocean) in `asset_viewer` (`verification_scenarios.{hpp,cpp}`), expanding the catalog to 41 verified entries with interactive camera, `Space` day-cycle, `F2`–`F6` sun/spectacle/time controls, `F1` reset, adaptive `?` help, and `--asset <scene-slug> --render-png` (`580f732`).
- `gl::BufferSubData` in `src/render/gl_loader.{hpp,cpp}` (`ffe6bfc`).

### Changed
- Replaced the initial miniature curved ocean cylinder and asymmetric sun path with a real 6,371 km horizontal ocean cylinder and exact symmetric 1:1 circle-bent-parallel-on-cylinder 1 AU sun orbit (`kSunOrbitHalfAngleDeg = 14.5°`, spanning `[-14.5°, +14.5°]`) for 50/50 day/night, uniform orbital speed, and constant radial distance (`6337ca3`).
- Moved `src/scenarios/` under `src/apps/physics_visualizer/scenarios/` (`aa58894`).
- Rebranded `src/tools/` → `src/apps/`, moved `digging_game` into `src/apps/digging_game/`, and promoted shared `camera_controller.{hpp,cpp}` into `src/render/` (`dg4_render_gl`) with zero cross-app includes; updated `CMakeLists.txt`, `Makefile`, `AGENTS.md` files, and skills (`cc73bb1`).
- Simplified `shaders/raytrace.comp`, `sky_model.{hpp,cpp}`, `cpu_raytracer.cpp`, `web/src/05-renderer-webgl2.js`, and `web/src/06-renderer-webgpu.js` to focus on ray tracing (removing ~305 lines of procedural terrain raymarching and analytic ground/wall special cases); miss shader now handles only the planetary curved ocean cylinder and 1 AU Cute Sun / sky dome (`ffe6bfc`).
- Updated `SurfaceFactor`/`AmbientScale`/`SunReaches` to treat `p.z < slab_back_z - 0.5` as outdoors with adaptive shadow bias `max(1e-3, 2e-4 * dist)` and compact 2-line aerial haze (`ffe6bfc`).

### Performance
- Eliminated per-pixel 96-step procedural terrain raymarching in favor of BVH4 `FarLandscapeMesh` triangles and added per-frame SSBO orphaning for all 5 dynamic GPU buffers, improving Windows Intel Iris Xe frame times from **170–232 ms (~5 FPS)** to locked **58–60.1 FPS (`16.6–17.2 ms` VSync-capped; ~7.2 ms actual CPU+GPU work)** even with `fume3d=180` (`ffe6bfc`).
- Reduced `web/index.html` bundle size from `262.5 KB` to `254.3 KB` while preserving exact 4-renderer parity and `464`-byte WGSL `Uniforms` (`ffe6bfc`).

### Fixed
- Eliminated underwater terrain triangle clipping via exact Sutherland-Hodgman shoreline clipping against the curved sea cylinder (`ffe6bfc`).
- Updated midnight backdrop test assertion to account for cool silver-blue moonlight glitter reflected from the `+12.5°` full moon on the curved ocean cylinder (`ffe6bfc`).
