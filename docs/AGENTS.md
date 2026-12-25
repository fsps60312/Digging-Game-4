---
description: AI rules for docs/ — SemVer 2.0.0 single source of truth, separated changelogs, and mandatory directory docs.
---

# `docs/` — AI Reference Guide

- **Single source of truth**: The current engine version lives in root `VERSION`. Never hardcode version numbers elsewhere; update `VERSION` and let CMake, Makefile, `web/build.js`, and `dg4::EngineVersion()` consume it.
- **Separated changelogs**: Never maintain an ever-growing root `CHANGELOG.md`. Write changes into `docs/versions/unreleased/CHANGELOG.md` during development, then promote to `docs/versions/vX.Y.Z/CHANGELOG.md` at release time. Run `make changelog` when an integrated `build/CHANGELOG.md` is needed.
- **Every folder gets a doc**: Every new directory under `docs/` must include a `README.md` (and `AGENTS.md` if it carries AI workflow rules).
- See `.agents/skills/versioning-and-gallery/SKILL.md` for the complete release and gallery archival workflow.
