## [0.3.0] - 2026-12-24

### Added
- Standalone 3D ray-traced `asset_viewer` executable with headless verification (`b61e7ce`).
- Round-roof Pod collider & 3D arch mesh for ceiling rotation and horizontal steering (`6e3920c`).
- Smooth per-vertex normal interpolation across ray tracer, Pod rounded roof, headlight cones, and OBJ meshes (`4f514cf`).
- Three procedural multi-material Pod liveries (**Deep-Earth Rig**, **Cobalt Vanguard**, **Crimson Rescue**) and `F8` switcher (`fb7e58f`).

### Changed
- Split `test_main.cpp`, `asset_viewer`, and `physics_visualizer` into focused modular translation units (`52f9912`).

### Fixed
- Mounted headlights on outer upper cheeks clear of the 50-blade iris drill (`d96d485`).
- Placed headlight bulbs inside opaque spotlight cones so the Pod hull is shielded from point-blank blowout (`b12bdf6`).
