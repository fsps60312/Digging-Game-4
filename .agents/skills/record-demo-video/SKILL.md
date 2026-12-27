---
name: record-demo-video
description: Use this skill when recording headless MP4 showcase videos or running closed-loop AI demos across digging_game, physics_visualizer, or asset_viewer using dg4_agent, VideoRecorder, and tools/record_demo.py.
---

# Record Demo Video & Agent Interface Skill

## 1. Available Tools

- **`build/make/dg4_agent`**: Unified zero-GL headless NDJSON agent controller spanning all 3 modes (`game`, `physics`, `asset`) in one session/MP4.
  - `--agent`: interactive bidirectional NDJSON on `stdin`/`stdout`.
  - `--script <file.jsonl>`: deterministic storyboard playback.
- **`build/make/asset_viewer --record-mp4 <out.mp4>`**: Turntable or scenario video (`--asset`, `--duration`, `--fps`, `--orbit-deg`, `--caption`, `--frames-dir`).
- **`build/make/physics_visualizer --record-mp4 <out.mp4>`**: Physics scenario video with 3D debug overlay and live HUD telemetry (`--scenario`, `--duration`, `--fps`, `--caption`, `--frames-dir`).
- **`tools/record_demo.py`**: Zero-dep Python client (`Dg4Agent` class + CLI shortcuts).
- **`tools/produce_video.py`**: Resolution/FPS-independent social & delta video producer (`draft` / `hd` / `full` / `ultra`, optional `--ssaa`, per-clip hash cache, scaled `ffmpeg` vector typography, crossfades, blurred outro, silent AAC track). Manifests & template live under `docs/videos/` (`intro_v0_9_1.json`, `delta_template.json`).

## 2. Archiving Convention

Save release demo videos and their reproducible `.jsonl` storyboards under:
```text
docs/versions/v<X.Y.Z>/gallery/demos/
  README.md
  <feature>_showcase.jsonl
  <feature>_showcase.mp4
```

## 3. Recommended Settings & Visual Verification

- Default resolution for quick AI demos: `640×360 @ 24 fps`, `crf: 20` (`libx264`, `yuv420p`, `+faststart`).
- Always verify output metadata with `ffprobe` (`h264`, `yuv420p`, exact dimensions/fps).
- Always visually inspect generated MP4s using `read_file` with `VideoOptions: { FPS: 1, ContentLayers: ["frames"] }` to confirm framing, captions, lighting, and zero glitches.
- Keep `dg4_agent` zero-external-dependency: use system `ffmpeg` via pipe (`VideoRecorder`), or `frames_dir` PNG fallback when `ffmpeg` is unavailable.
