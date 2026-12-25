## [0.2.0] - 2026-12-24

### Added
- Standalone 3D `physics_visualizer` executable, genuine 3D debug overlay, and initial 8 shared physics scenarios (`c12b0c3`).
- Scalable scenario catalog with auto-IDs, slugs, categories, paged navigation, and CLI filters (`d56221f`).
- Isolated per-case scenario files under `src/scenarios/cases/` (`b8d44bc`), adding scenarios `#12`–`#17`: hypersonic impact, high-speed 1-block gap jump, vertical drop, corner drop, diagonal ceiling impact, and upward overhang wedge (`c7531b6`, `83619ae`).
- On-screen `?` (`/`) help overlay and console help for `digging_game` and `physics_visualizer` (`2a47114`).

### Changed
- Upgraded build systems and documentation from C++20 to **C++23** (`ca8452e`).
- Upgraded circle and rectangle collision detection to exact full-perimeter 2D solvers and enabled Makefile header dependency tracking (`a720074`).

### Fixed
- Dark fume tail rendering caused by inward tetrahedron winding, deep translucency accumulation, and faint smoke shadow casting (`00f016a`).
