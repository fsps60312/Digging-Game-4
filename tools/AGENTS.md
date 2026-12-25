---
description: Rules for build/documentation helper scripts under tools/.
---

# `tools/` — AI Reference Guide

- Keep scripts strictly **zero external dependencies** (Python 3 standard library only).
- Never commit generated outputs (`build/CHANGELOG.md`, temporary reports) into the repository root; source changelogs live per-version under `docs/versions/vX.Y.Z/CHANGELOG.md` and `docs/versions/unreleased/CHANGELOG.md`.
- Keep `tools/generate_changelog.py`'s SemVer 2.0.0 regex and §11 precedence comparator in parity with `src/core/version.cpp` and `web/build.js`.
