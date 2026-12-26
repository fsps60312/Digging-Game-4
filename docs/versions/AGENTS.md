---
description: AI checklist for creating version folders, release.json manifests, generated Markdown/HTML viewers, and unified galleries.
---

# `docs/versions/` — AI Reference Guide

## Single Source of Truth (`release.json`)

- Every release directory must be named `v<MAJOR>.<MINOR>.<PATCH>` (or valid SemVer 2.0.0 with optional pre-release/build suffix) and contain a `release.json` manifest.
- `unreleased/` holds ongoing work before the next version bump and also uses `unreleased/release.json`.
- **Do not hand-edit generated `.md` or `.html` files** under `docs/versions/`. Edit `release.json`, then run:
  ```bash
  make docs                                       # regenerates Markdown + interactive HTML
  python3 -B tools/build_docs.py --check          # verifies schemas, media & zero drift
  ```
- Generated outputs per version:
  - `docs/versions/index.html`: Unified interactive changelog, filter/search UI, lightbox, and playable MP4 demo viewer (works via both `file://` and GitHub Pages).
  - `docs/versions/vX.Y.Z/index.html`: Standalone per-version interactive viewer.
  - `README.md`, `CHANGELOG.md`, and `gallery/**/README.md`: GitHub-browsable Markdown (satisfies `tests/test_version.cpp` directory-doc checks).

## Unified Gallery Layout (Mandatory When Archiving Renders)

Every `docs/versions/vX.Y.Z/gallery/` directory must contain all three subfolders, each listed in `release.json` (zero orphaned media files):

- `failed/`: Renders that exposed a defect (clipping, z-fighting, lighting blowout, striping, wrong angle). Keep them and document `defect`, `resolution`, and `resolvedBy`.
- `iterations/`: Non-buggy intermediate passes superseded by later visual polish/tuning.
- `passed/`: Verified final renders matching the released version, with exact CLI `command` strings.
- `demos/` *(optional)*: MP4 showcase videos (`+faststart` H.264) and `.jsonl` storyboards generated via `dg4_agent`.

Keep PNGs losslessly zlib-compressed (`level=9`) and small enough for git history. Never delete failed renders once archived.
