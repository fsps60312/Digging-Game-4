# `v0.8.0` Demo Videos

Archived MP4 showcase videos and reproducible `.jsonl` storyboards generated headlessly via `dg4_agent` (`VideoRecorder` → system `ffmpeg`/`libx264`).

## `v0_8_0_showcase.mp4`
- **Storyboard**: [`v0_8_0_showcase.jsonl`](v0_8_0_showcase.jsonl)
- **Specs**: `640×360 @ 24 fps`, `10.0s` (`240` frames), H.264 `yuv420p` (`+faststart`)
- **Acts**:
  1. Afternoon surface driving & braking past stations with bilinear far terrain, cute sun, and sub-pixel jitter.
  2. Aerial sweep over arbitrary-X non-repeating terrain at `x = +120,000 m`.
  3. Cute Sun virtual look-at & viewport-anchored Fireworks spectacle at sunset.
  4. Multi-app transition into `physics` (`high-speed-gap-jump` + 3D debug overlay) and `asset` (Cobalt Pod turntable).
- **Reproduction**:
  ```bash
  ./build/make/dg4_agent --script docs/versions/v0.8.0/gallery/demos/v0_8_0_showcase.jsonl
  ```
