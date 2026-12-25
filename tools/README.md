# `tools/` — Build & Documentation Utilities

Zero-external-dependency Python 3 scripts used for build-time documentation and maintenance tasks.

## Scripts

- [`generate_changelog.py`](generate_changelog.py): Aggregates separated per-version changelogs from `docs/versions/unreleased/CHANGELOG.md` and `docs/versions/v*/CHANGELOG.md` into a single SemVer 2.0.0 descending-ordered changelog (`build/CHANGELOG.md`).
  - Generate: `make changelog` (or CMake target `changelog`, or `python3 tools/generate_changelog.py --output build/CHANGELOG.md`).
  - Validate only: `python3 tools/generate_changelog.py --check`.
