# Digging Game 4 — `v0.3.0`

**Release Date**: 2026-12-24  
**Commit Range**: `b61e7ce`..`fb7e58f`  
**Git Tag**: `v0.3.0` (`fb7e58f`)  
**Changelog**: [`CHANGELOG.md`](CHANGELOG.md)

## Overview

Introduced the standalone **`asset_viewer`**, modularized large translation units, added smooth per-vertex normals in the ray tracer, refined the articulated Pod with a rounded roof for ceiling steering and shielded cheek-mounted headlights, and added 3 procedural Pod liveries.

## Highlights

- Standalone 3D ray-traced `asset_viewer` reusing `dg4_sim` + `dg4_render_gl` to inspect the Pod, OBJ+MTL models, 16 3D blocks, and 3D particles.
- Round-roof Pod collider & 3D arch mesh (`18_ceiling_slide_steer` scenario) enabling smooth rotation and horizontal control while pressed against ceilings.
- Headlights relocated to outer upper cheeks clear of the 50-blade drill, with bulbs seated inside opaque spotlight cones to prevent hull blowout.
- Smooth per-vertex normal interpolation in `shaders/raytrace.comp` applied to Pod roof arch, headlight cones, and OBJ meshes.
- Modularized `test_main.cpp`, `asset_viewer`, and `physics_visualizer` into focused translation units.
- Procedural multi-material Pod liveries: **Deep-Earth Rig**, **Cobalt Vanguard**, and **Crimson Rescue** (`F8` switcher in viewer).

## Gallery

*(No PNG verification renders — headless PNG export was introduced in `v0.4.0`.)*
