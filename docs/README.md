# Digging Game 4 — Documentation

Central documentation index for **Digging Game 4**.

## Contents

- [`developer/`](developer/README.md): Developer idea backlog and subsystem code map, published from the independent [`www/`](../www/) website.
- [`versions/`](versions/README.md): Release notes, separated per-version `CHANGELOG.md` files, and development render galleries (`failed/`, `iterations/`, `passed/`) for every Semantic Versioning 2.0.0 milestone from `v0.1.0` through `v0.7.0`, plus `unreleased/`.
- Root [`VERSION`](../VERSION): Single source of truth for the engine's SemVer 2.0.0 string (`0.7.0`).
- [`tools/generate_changelog.py`](../tools/generate_changelog.py): Build script that aggregates `docs/versions/*/CHANGELOG.md` into `build/CHANGELOG.md` on demand (`make changelog` or CMake target `changelog`).

## Semantic Versioning 2.0.0 Policy

Digging Game 4 adheres to [Semantic Versioning 2.0.0](https://semver.org/spec/v2.0.0.html) (`MAJOR.MINOR.PATCH[-prerelease][+build]`):

- **Pre-1.0 (`0.y.z`)**:
  - Increment `MINOR` (`0.y+1.0`) for new subsystems, rendering/physics milestones, or breaking architectural changes.
  - Increment `PATCH` (`0.y.z+1`) for bug fixes, visual polish, and documentation-only updates within a milestone.
- **Stable (`>= 1.0.0`)**:
  - `MAJOR`: incompatible public library/CLI/asset ABI changes.
  - `MINOR`: backwards-compatible features.
  - `PATCH`: backwards-compatible bug fixes.
- **Pre-release & Build Metadata**: Supported by `src/core/version.cpp`, `CMakeLists.txt`, `Makefile`, `web/build.js`, and `tools/generate_changelog.py`.

## Repository Documentation Invariant

Every directory in the repository (excluding VCS/build folders `.git`, `.vs`, `build`, `out`) contains at least one documentation file (`README.md`, `AGENTS.md`, or `SKILL.md`). This is enforced automatically by `tests/test_version.cpp` during `make test`.
