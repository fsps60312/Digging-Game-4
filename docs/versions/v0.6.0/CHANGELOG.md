## [0.6.0] - 2026-12-24

### Added
- Cute 3D celestial sun (`z = -2600`, radius `128`, 12 scalloped petals, smooth halo, SDF kawaii face) with initial 6 expression modes and `--sun-sheet` / `--sun-expr` viewer flags (`60545dc`).
- `reacting_to_pod` state so the sun relaxes independently when idle and faces the Pod only during active reactions (`3a4bc53`).
- `CuteSunMode::Wince` (`> <` eyes) and `CuteSunMode::Sleepy` (dawn/sunset doze), delayed reaction queue (`0.15–0.55 s`), and 3 distant sky spectacles (**Rocket Launch**, **Fireworks**, **Meteor**) across CPU, OpenGL 4.3, WebGL 2, and WebGPU (`f14c1f8`).
- Semantic Versioning 2.0.0 core module (`src/core/version.hpp/.cpp`), root `VERSION`, `--version`/`-v` CLI flags, separated per-version changelogs with `tools/generate_changelog.py`, unified development galleries (`v0.4.0`–`v0.6.0`), and automated directory-doc tests.

### Changed
- Replaced sun facing frame with true world-space `+Z` neutral orientation so reacting aligns `face_fwd` directly along `dir(pod.pos - sun.pos)` (`6a471dd`, `6201215`).
- Resized WebGPU `Uniforms` buffer `368 → 432 → 464` bytes for cute sun and sky-event parameters.

### Fixed
- Eliminated faint circular halo cutoff ring and separated overlapping smile / `'o'` mouth during `CuriousTilt` (`60545dc` polish).
- Widened Rocket/Meteor early-out boxes with `SmoothStep` glow fades to eliminate rectangular glow clipping, and lowered Fireworks burst height so the full 16-arm starburst fits unclipped in 16:9 (`f14c1f8`).
