# Unreleased Changes

Upcoming work planned for the next release after `v0.9.1`.

- [`CHANGELOG.md`](CHANGELOG.md): Running changelog notes awaiting promotion to the next SemVer 2.0.0 release folder.

## Planned Focus

- Cap fullscreen internal resolution / pixel budget in the web preview (`dpr <= 1.0` or ~1.0–1.2M px cap) to avoid `1920x1280` GPU overload on HiDPI displays.
- Two-level / cached static BVH separating static far-terrain, stations, grid, and guardrails from dynamic pod, particles, and traffic cones to push per-frame CPU BVH rebuild well below `3 ms`.
