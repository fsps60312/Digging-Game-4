## [0.9.0] - 2026-12-26

### Added
- Headless MP4 `VideoRecorder` (`src/render/video_recorder.{hpp,cpp}`) streaming raw RGBA8 frames to system `ffmpeg`/`libx264` (`yuv420p`, `+faststart`) with a `frames_dir` PNG sequence fallback and `CompositeHudOverlay` caption support (`a775ec3`).
- Unified headless NDJSON agent controller and storyboard recorder `dg4_agent` (`src/apps/demo_recorder/`) spanning `game`, `physics`, and `asset` modes in a single session/MP4, plus `--record-mp4` CLI support in `asset_viewer` and `physics_visualizer` (`dg4_viewer_core`) (`a775ec3`).
- Zero-dependency Python agent client (`tools/record_demo.py`), automated recorder/agent tests (`tests/test_demo_recorder.cpp`), `record-demo-video` skill (`.agents/skills/record-demo-video/SKILL.md`), and archived `v0.8.0` showcase video under `docs/versions/v0.8.0/gallery/demos/` (`a775ec3`).
- Multi-material 3D boundary **Danger Sign** asset (`assets/models/danger_sign/DangerSign.{obj,mtl}`: 1,654 triangles, 10 materials, 584 smooth normals, outward CCW winding) placed at both ends of the Digging Game 2 main map (`gx = -51 / x = -303.0` and `gx = +50 / x = +303.0`, angled `±10°` inward) with native + WebAssembly parity (`853d252`).
- Double-precision 6-DOF rigid-body solver (`Quatd` + `RigidBody3D`, `src/physics/rigid_body_3d.{hpp,cpp}`) featuring exponential-map quaternion integration, principal-axis inertia tensor, body-frame Euler gyroscopic coupling, and sleep hysteresis (`0d7d2d4`).
- **Smashable 3D traffic cones** (`TrafficConeSystem`, `src/world/props/traffic_cone_system.{hpp,cpp}`): 10 staggered procedural 3D cones (`cone_rubber`, `cone_orange`, `cone_white`) beyond both Danger Signs (`x = ±307.5..±319.5`) simulated with a 6-iteration PGS sequential-impulse solver against ground/blocks (internal-edge suppression), Danger Signs, guardrails, live 3D Pod hull/drill/tracks, and neighboring cones for chain-reaction bowling (`tests/test_traffic_cones.cpp`) (`0d7d2d4`).
- Indestructible non-grid `StaticBox2D` obstacle support in `ICollisionWorld`, `WorldGrid`, `Pod::ResolveBodyBlockCollisions`, and `PodTrack::ResolveGearCollisions` (without setting `g.collided_cell`, keeping obstacles non-drillable) (`8ecb504`).
- **3D L-shaped industrial steel guardrails** (`GuardRailSystem`, `src/world/props/guard_rail_system.{hpp,cpp}`): 6-material procedural guardrails running from each Danger Sign (`x = ±305.6`) along the rear shoulder (`z = -4.4`) to `x = ±324.0`, then turning 90° across the full road slab (`z ∈ [-4.4, +2.35]`, height `3.70`) with corrugated W-beams, diagonal yellow/black hazard stripes, reflective collars, and glowing amber beacon caps to block driving until the player flies over them (`tests/test_guard_rails.cpp`) (`8ecb504`).
- Verification gallery (`docs/versions/v0.9.0/gallery/passed/`) and reproducible showcase MP4 (`docs/versions/v0.9.0/gallery/demos/v0_9_0_showcase.mp4`).

### Changed
- Moved `camera_controller.cpp` to `dg4_render_cpu` so headless tools (`dg4_agent`, `asset_viewer --record-mp4`, `dg4_tests`) share exact camera behavior without GL deps (`a775ec3`).
- Extended `World::LoadStationFromMemory()` with `case 5:` (`DangerSign`) and updated `web/src/01-wasm-world.js` / `web/test_verify.js` (`stationsLoaded === 6`) (`853d252`).
- Added `Pod::FacingYaw()` and `Pod::WorldTransform()` read-only accessors for 3D prop collision (`0d7d2d4`).
- Updated WebAssembly `build/wasm/dg4_engine.wasm`, `web/index.html`, and `web/blogspot-post.html` for full boundary hazard parity (`853d252`, `0d7d2d4`, `8ecb504`).
