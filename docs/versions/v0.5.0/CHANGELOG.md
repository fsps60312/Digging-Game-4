## [0.5.0] - 2026-12-24

### Added
- Procedural sky, 4-layer far alpine landscape, meadow ground plane, recessed soil cave back wall, and animated 24-hour day/night cycle (`3690222`).
- Zero-dependency dual **WebGPU / WebGL 2** playable web preview (`web/index.html`) and Blogspot HTML post snippet (`web/blogspot-post.html`) loading large assets from GitHub (`6c75b51`).
- 1:1 dual `PodTrack`, outer-tangent belt teeth, and partial-block digging physics on the web preview (`01fcfb1`).

### Fixed
- Vertical ridge striping artifacts on far landscape hills/mountains (`3690222` visual polish v1 -> v2 -> v3).
- Upside-down vertical camera basis in WebGL 2 and WebGPU web shaders (`6002b05`).
- `RigidBody` 3D Z-axis integration bug that broke digging after 180° turns (`58d44bc`).
