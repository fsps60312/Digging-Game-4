# Digging Game 4 — `v0.6.0`

**Release Date**: 2026-12-24  
**Commit Range**: `60545dc`..`f14c1f8`  
**Git Tag**: `v0.6.0` (`HEAD` after versioning commit)  
**Changelog**: [`CHANGELOG.md`](CHANGELOG.md)  
**Gallery**: [`gallery/README.md`](gallery/README.md) (7 failed, 0 iterations, 7 passed)

## Overview

Added the **Cute 3D Celestial Sun** (`z = -2600`, radius `128`, 12 scalloped petals, smooth golden halo, SDF kawaii face), 8 expressive moods including `Wince` and `Sleepy`, world-space `dir(pod.pos - sun.pos)` pod facing when reacting, a natural delayed-reaction queue (`0.15–0.55 s`), and 3 distant sky spectacles (**Rocket Launch**, **Fireworks**, **Meteor**) with full parity across CPU, OpenGL 4.3, WebGL 2, and WebGPU.

## Highlights

- Cute 3D sun with scalloped petals, smooth golden halo, and SDF facial expressions (`60545dc`).
- Pod-facing only while actively reacting (`3a4bc53`), world-space `+Z` neutral frame aligned directly along `dir(pod.pos - sun.pos)` (`Dot > 0.999`) (`6a471dd`, `6201215`).
- `CuteSunMode::Wince` (`> <` squeezed eyes) and `CuteSunMode::Sleepy` (dawn/sunset half-lidded yawn/doze), natural delayed-reaction queue (`0.15–0.55 s`), and 3 distant sky spectacles (**Rocket**, **Fireworks**, **Meteor**) layered between the sun and alpine peaks (`f14c1f8`).
- `asset_viewer` CLI flags: `--sun-sheet`, `--sun-expr <0..7>`, `--sun-react`, `--sky-event rocket|fireworks|meteor`.
- Full 4-renderer parity (CPU `sky_model.cpp`, OpenGL 4.3 `raytrace.comp`, WebGL 2 `05-renderer-webgl2.js`, WebGPU `06-renderer-webgpu.js` with `Uniforms` resized `368 → 432 → 464` bytes).
