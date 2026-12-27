---
description: Rules for build/documentation helper scripts under tools/.
---

# `tools/` — AI Reference Guide

- Keep scripts strictly **zero external dependencies** (Python 3 standard library only) and run with `python3 -B` to avoid creating `__pycache__/`.
- Never commit generated outputs (`build/CHANGELOG.md`, temporary reports) into the repository root; source release manifests live per-version under `docs/versions/vX.Y.Z/release.json` and `docs/versions/unreleased/release.json`.
- Keep `tools/build_docs.py` and `tools/generate_changelog.py`'s SemVer 2.0.0 regex and §11 precedence comparator in parity with `src/core/version.cpp` and `web/build.js`.
- `tools/produce_video.py` drives `build/make/dg4_agent` + system `ffmpeg` from manifests under `docs/videos/`, caching raw clips under `build/videos/cache/` and writing final MP4s under `out/videos/`.
