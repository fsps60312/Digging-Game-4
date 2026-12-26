# `v0.9.0` Demo Videos

Archived MP4 showcase videos and reproducible `.jsonl` storyboards generated headlessly via `dg4_agent` (`VideoRecorder` → system `ffmpeg`/`libx264`).

## `v0_9_0_showcase.mp4`
- **Storyboard**: [`v0_9_0_showcase.jsonl`](v0_9_0_showcase.jsonl)
- **Specs**: `640×360 @ 24 fps`, `7.5s` (`180` frames), H.264 `yuv420p` (`+faststart`)
- **Acts**:
  1. Pod drives right past the Right Danger Sign (`x = +303.0`), smashes through all 5 staggered 6-DOF 3D traffic cones (cones bounce off the L-shaped guardrail and tumble off the front edge), and is physically blocked by Leg 2 (`x = +324.0`).
  2. Pod engages propeller thrust to lift off, fly cleanly over the L-shaped guardrail, and land on the far side (`x > 327.0`).
- **Reproduction**:
  ```bash
  ./build/make/dg4_agent --script docs/versions/v0.9.0/gallery/demos/v0_9_0_showcase.jsonl
  ```
