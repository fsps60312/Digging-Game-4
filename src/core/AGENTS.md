---
description: Core math, AABB, RNG, event queues, diagnostic logging, and path resolution in src/core/.
---

# `src/core/` — Zero-Dependency Core Utilities

Part of `dg4_core`. Must never depend on OpenGL, X11, simulation, or rendering headers.

## Components

- `constants.hpp`: Shared math/world/workgroup constants (`kGravity`, `kBlockWidth/Height/Depth`, `kWorkGroupSizeX/Y`).
- `math.hpp`: Column-major `Mat4<T>` (`m[col][row]`, matching OpenGL/GLM), `Vec2/3/4<T>`, `Translate/Scale/Rotate`, `InverseRigid`, `Inverse`, `SmoothTo`, `std::bit_cast` float-bit helpers, and exact bit-level `FloatToHalfConservative(f, round_down)` + `HalfToFloat`.
- `aabb.hpp`: `AABB` (`mn`, `mx`, `Expand`, `SurfaceArea`, `OverlapArea`).
- `rng.hpp`: Instance-based deterministic `Rng` (SplitMix64 + xoshiro256++). Never introduce a global RNG.
- `events.hpp`: Flat `WorldEvents` queues (`gravel_spawns`, `fume_spawns`, `blocks_destroyed`, `pod_impacts`) for zero-overhead communication between physics and particles/gameplay.
- `log.hpp` / `log.cpp`: Thread-safe timestamped logger writing to `digging_game.log` (flushed per line), console, and Win32 `OutputDebugStringA`. Also disables Win32 Console `ENABLE_QUICK_EDIT_MODE` (prevents accidental console-click freezes) and installs `std::set_terminate` + Win32 SEH / POSIX signal crash flushers.
- `paths.hpp`: `ResolveProjectPaths()` walks up parent directories from CWD and `argv[0]` so Visual Studio 2026 (`out/build/x64-Release/`) and CLI runs locate `assets/`, `shaders/`, and `digging_game.log` automatically.
- `version.hpp` / `version.cpp`: Strict Semantic Versioning 2.0.0 parser (`ParseSemVer`), §11 precedence comparator (`CompareSemVer`), formatter (`FormatSemVer`), and immutable `EngineVersionString()` / `EngineVersion()` accessors compiled from root `VERSION` via `DG4_VERSION_STRING`.

## Invariants

- Simulation math uses `double` (`Vec3d`, `Mat4d`); GPU-packed buffers convert to `float` (`Vec3f`, `Vec2f`).
- `FloatToHalfConservative` MUST always guarantee `HalfToFloat(lo) <= f <= HalfToFloat(hi)` for watertight BVH4 bounds (verified by `TestMathAndFp16`).
