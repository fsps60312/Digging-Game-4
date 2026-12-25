---
description: AI checklist for creating version folders, separated changelogs, and unified failed/iterations/passed galleries.
---

# `docs/versions/` — AI Reference Guide

## Folder Naming & Required Files

- Every release directory must be named `v<MAJOR>.<MINOR>.<PATCH>` (or valid SemVer 2.0.0 with optional pre-release/build suffix) and contain:
  - `README.md` (overview, commit range, highlights, verification commands, links)
  - `CHANGELOG.md` (Keep-a-Changelog entry starting with `## [X.Y.Z] - YYYY-MM-DD`)
- `unreleased/` holds ongoing work before the next version bump and must contain `README.md` + `CHANGELOG.md`.

## Unified Gallery Layout (Mandatory When Archiving Renders)

Every `docs/versions/vX.Y.Z/gallery/` directory must contain all three subfolders, each with its own `README.md`:

- `failed/`: Renders that exposed a defect (clipping, z-fighting, lighting blowout, striping, wrong angle). Keep them and document the root cause and fixing commit.
- `iterations/`: Non-buggy intermediate passes superseded by later visual polish/tuning.
- `passed/`: Verified final renders matching the released version, with exact CLI reproduction commands.

Keep PNGs losslessly zlib-compressed (`level=9`) and small enough for git history. Never delete failed renders once archived.
