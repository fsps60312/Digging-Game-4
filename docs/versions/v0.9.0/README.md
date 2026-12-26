# Digging Game 4 — `v0.9.0`

**Release Date**: 2026-12-26  
**Commit Range**: `a775ec3`..`8ecb504`  
**Git Tag**: `v0.9.0` (`HEAD` after release commit)  
**Changelog**: [`CHANGELOG.md`](CHANGELOG.md)  
**Gallery**: [`gallery/README.md`](gallery/README.md) (0 failed, 0 iterations, 3 passed, 1 demo)

## Overview

Adds a **zero-dependency headless MP4 recording and multi-app agent interface** (`VideoRecorder`, `dg4_agent`, `tools/record_demo.py`) alongside a complete, physically simulated **boundary hazard gauntlet** at both ends of the main map: multi-material 3D **Danger Signs**, **smashable 3D traffic cones** running on a new double-precision **6-DOF rigid-body solver** (`Quatd` + `RigidBody3D` + PGS), and **3D L-shaped industrial steel guardrails** that block driving until the player flies over them — all with full native C++ and WebAssembly parity.

## Highlights

- **Headless MP4 recorder & unified agent interface** (`a775ec3`):
  - `VideoRecorder` (`src/render/video_recorder.{hpp,cpp}`) pipes raw RGBA8 frames to system `ffmpeg` (`libx264`, `yuv420p`, `+faststart`) with a `frames_dir` PNG sequence fallback and `HudOverlay` caption compositing.
  - `dg4_agent` (`src/apps/demo_recorder/`) provides unified NDJSON (`--agent`) and deterministic storyboard (`--script <file.jsonl>`) control across `game`, `physics`, and `asset` modes, with `asset_viewer --record-mp4`, `physics_visualizer --record-mp4`, `tools/record_demo.py`, and `.agents/skills/record-demo-video/SKILL.md`.
- **3D boundary Danger Signs** (`853d252`):
  - Procedural multi-material Wavefront asset `assets/models/danger_sign/DangerSign.{obj,mtl}` (`1,654` triangles, `10` materials, `584` smooth normals, strict outward CCW winding) mounted on indestructible `Ground` at both map ends (`gx = -51 / x = -303.0` and `gx = +50 / x = +303.0`).
  - Integrated into both native `World` and WebAssembly `World::LoadStationFromMemory(5, ...)` (`DG4_STATION_SPECS`).
- **6-DOF RigidBody3D & smashable 3D traffic cones** (`0d7d2d4`):
  - Double-precision `Quatd` + `RigidBody3D` (`src/physics/rigid_body_3d.{hpp,cpp}`) with exponential-map quaternion integration, principal-axis inertia, Euler gyroscopic coupling, and sleep hysteresis.
  - `TrafficConeSystem` (`src/world/props/traffic_cone_system.{hpp,cpp}`) places 5 staggered cones beyond each Danger Sign (`x = ±307.5..±319.5`) solved via 6-iteration PGS with Coulomb friction against ground/blocks (with internal-edge seam suppression), Danger Signs, guardrails, live 3D Pod hull/drill/tracks, and neighboring cones.
- **3D L-shaped road-blocking guardrails** (`8ecb504`):
  - Added indestructible non-grid `StaticBox2D` obstacles to `ICollisionWorld` / `WorldGrid` / `Pod` / `PodTrack`.
  - `GuardRailSystem` (`src/world/props/guard_rail_system.{hpp,cpp}`) runs from each Danger Sign (`x = ±305.6`) along the rear shoulder (`z = -4.4`) to `x = ±324.0`, then turns 90° across the road (`z ∈ [-4.4, +2.35]`, height `3.70`) with 3-ridge corrugated W-beams, diagonal yellow/black hazard stripes, reflective collars, and glowing amber beacon caps.
