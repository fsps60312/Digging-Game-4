# Digging Game 4 — `v0.2.0`

**Release Date**: 2026-12-24  
**Commit Range**: `00f016a`..`2a47114`  
**Git Tag**: `v0.2.0` (`2a47114`)  
**Changelog**: [`CHANGELOG.md`](CHANGELOG.md)

## Overview

Hardened physics accuracy, upgraded the codebase to **C++23**, and built the standalone **`physics_visualizer`** with 18 isolated, auto-indexed headless verification scenarios and an in-engine `?` help overlay.

## Highlights

- Upgraded both `CMakeLists.txt` and `Makefile` (with `-MMD -MP` header dependency tracking) to **C++23**.
- Upgraded circle and rectangle collision detection to exact full-perimeter 2D solvers.
- Created `physics_visualizer` with genuine 3D physics debug overlay (velocity, force, springs, contacts), scalable paging (`>10` scenarios), and CLI filters.
- Split all 18 scenarios into isolated files under `src/scenarios/cases/`, including hypersonic impact, 1-block gap jump, high-speed vertical/corner drops, diagonal ceiling impact, and upward overhang wedge.
- Fixed dark fume tail artifact (outward tetrahedron winding, opaque fallback after 8 translucent layers, skip shadow-casting on faint smoke).
- Added `?` (`/`) on-screen help overlay and console help to both `digging_game` and `physics_visualizer`.

## Gallery

*(No PNG verification renders — headless PNG export was introduced in `v0.4.0`.)*
