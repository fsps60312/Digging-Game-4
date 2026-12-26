---
name: versioning-and-gallery
description: Use this skill when bumping the Semantic Versioning 2.0.0 VERSION file, authoring per-version changelogs, generating the integrated CHANGELOG.md, or archiving failed/iterations/passed development render galleries under docs/versions/.
---

# Versioning, Changelogs & Development Gallery Skill

## 1. Single Source of Truth

- Root `VERSION` holds the exact SemVer 2.0.0 string (`MAJOR.MINOR.PATCH[-prerelease][+build]`).
- `CMakeLists.txt`, `Makefile`, `src/core/version.cpp` (`dg4::EngineVersion()`), `web/build.js` (`DG4_VERSION`), and `tools/generate_changelog.py` all read from `VERSION`. Never hardcode version strings elsewhere.

## 2. Release Bump Procedure

1. Decide the next SemVer 2.0.0 version:
   - Pre-1.0 (`0.y.z`): bump `MINOR` for new subsystems/milestones/breaking changes, `PATCH` for fixes/polish/docs.
   - Stable (`>= 1.0.0`): bump `MAJOR` (breaking), `MINOR` (compatible feature), `PATCH` (compatible fix).
2. Update root `VERSION`.
3. Create `docs/versions/v<X.Y.Z>/release.json` (and reset `docs/versions/unreleased/release.json` if promoting items).
4. Run `make docs` (`python3 -B tools/build_docs.py`) to regenerate `docs/versions/README.md`, `docs/versions/index.html`, per-version `README.md`/`CHANGELOG.md`/`index.html`, and gallery READMEs.
5. Rebuild web bundles (`node web/build.js`) so `web/index.html` and `web/blogspot-post.html` pick up the new `DG4_VERSION`.
6. Run verification:
   - `make -j4 && make test` (runs `tests/test_version.cpp` including `release.json`, HTML viewer & directory-doc checks)
   - `python3 -B tools/build_docs.py --check`
   - `make changelog && python3 -B tools/generate_changelog.py --check`
   - `node web/test_verify.js`
7. After committing, create a local annotated tag (`git tag -a v<X.Y.Z> -m "Digging Game 4 v<X.Y.Z>"`). Do not push unless requested.

## 3. Archiving Verification Renders (Mandatory)

Whenever you render PNGs to verify visual changes during development, **save every meaningful render — including failed ones — before overwriting**:

- `docs/versions/v<X.Y.Z>/gallery/failed/`: renders exposing bugs/artifacts (document root cause & fix).
- `docs/versions/v<X.Y.Z>/gallery/iterations/`: non-buggy intermediate passes superseded by later tuning.
- `docs/versions/v<X.Y.Z>/gallery/passed/`: verified final renders with exact CLI reproduction commands.
- `docs/versions/v<X.Y.Z>/gallery/demos/`: recorded MP4 showcase videos and reproducible `.jsonl` storyboards generated via `dg4_agent`.

Every `gallery/` folder must contain all three subfolders (`failed/`, `iterations/`, `passed/`), each with a `README.md` embedding previews and explaining every image. Losslessly zlib-compress (`level=9`) uncompressed PNGs from `png_encoder.cpp` before committing.

## 4. Directory Documentation Invariant

Every directory in the repository (excluding `.git`, `.vs`, `build`, `out`) must contain at least one of `README.md`, `AGENTS.md`, or `SKILL.md`. Enforced automatically by `TestVersioningAndDocs()` in `tests/test_version.cpp`.
