## [0.1.0] - 2026-12-23

### Added
- Zero-external-dependency native C++/OpenGL 4.3 Core engine architecture split into `dg4_core`, `dg4_render_cpu`, `dg4_sim`, `dg4_platform`, and `dg4_render_gl` (`e996068`).
- Precision double-precision 4-phase adaptive rigid-body physics (`ResetForces -> ComputeForces -> GetMaxSafeDt -> UpdateVelocity -> UpdatePosition`).
- Instance-based SBVH/SAH to 64-byte FP16 BVH4 builder and compute-shader ray tracer.
- Thread-safe file/console diagnostic logger (`digging_game.log`), crash flushers, and auto asset/shader root resolution (`6ef7292`).
- Hierarchical `AGENTS.md` guides and `.agents/skills/` workflows (`af351df`).

### Fixed
- GPU translucency/TDR freezes, Win32 QuickEdit console stall, default VSync enablement, and per-frame stall breakdown logging (`4bad42f`).
