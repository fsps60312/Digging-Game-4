# Digging Game 4 — `v0.5.0`

**Release Date**: 2026-12-24  
**Commit Range**: `3690222`..`58d44bc`  
**Git Tag**: `v0.5.0` (`58d44bc`)  
**Changelog**: [`CHANGELOG.md`](CHANGELOG.md)  
**Gallery**: [`gallery/README.md`](gallery/README.md) (3 failed, 2 iterations, 5 passed)

## Overview

Added the full procedural sky, 4-layer far alpine landscape, ground meadow plane, recessed soil cave back wall, and animated 24-hour day/night cycle — plus the zero-dependency dual **WebGPU / WebGL 2** playable browser preview and Blogspot HTML post block with 1:1 dual tracks and partial-block digging physics.

## Highlights

- Procedural sky, 4-layer mountain/hill silhouette landscape, meadow ground plane, recessed soil back wall behind cave holes, and 24-hour day/night cycle (`3690222`).
- Dual WebGPU (primary) + WebGL 2 (fallback) browser port under `web/` (`web/index.html` and `web/blogspot-post.html`) streaming assets from GitHub Pages with `raw.githubusercontent.com` fallback (`6c75b51`).
- Fixed upside-down camera basis in WebGL 2 / WebGPU shaders (`6002b05`).
- Ported 1:1 dual `PodTrack`, outer-tangent belt teeth, and partial-block digging physics to web preview (`01fcfb1`).
- Fixed `RigidBody` 3D Z-axis integration so digging stays working after 180° turns (`58d44bc`).
