# Social & Delta Video Manifests

Reusable, resolution-independent JSON manifests driven by [`tools/produce_video.py`](../../tools/produce_video.py) (`dg4_agent` + system `ffmpeg`). Outputs render into `out/videos/` (gitignored) with per-clip caching under `build/videos/cache/`.

## Files

- [`intro_v0_9_1.json`](intro_v0_9_1.json): 7-act full introduction video (~40 s) showcasing Digging Game 4 `v0.9.1` + branded outro.
- [`youtube_showcase_v0_9_1.json`](youtube_showcase_v0_9_1.json): Extended 10-chapter YouTube showcase (~1m 45s) covering all 5 stations, 16 blocks, 3D particles, full 24h day/night cycle, all 3 sky spectacles, boundary gauntlet, and 3 physics stress tests — plus auto-generated `1280×720` thumbnail PNG & timestamped `_youtube.txt` chapters.
- [`delta_template.json`](delta_template.json): Copy-ready template for future feature / release delta videos (10–15 s).

## Workflow (Draft → Inspect → Full HD / YouTube 1440p)

```bash
# 1. Fast draft preview (640x360 @ 24 fps)
python3 -B tools/produce_video.py docs/videos/intro_v0_9_1.json --quality draft

# 2. Full HD social master (1920x1080 @ 30 fps, H.264 High, yuv420p, AAC, +faststart)
python3 -B tools/produce_video.py docs/videos/intro_v0_9_1.json --quality full

# 3. YouTube 1440p VP9/AV1 master (renders 1080p30, Lanczos-upscales to 2560x1440 + crisp 1440p text, chapters & thumbnail)
python3 -B tools/produce_video.py docs/videos/youtube_showcase_v0_9_1.json --quality youtube_1440p

# Optional: 1080p @ 60 fps or 2x2 SSAA
python3 -B tools/produce_video.py docs/videos/intro_v0_9_1.json --quality ultra
python3 -B tools/produce_video.py docs/videos/intro_v0_9_1.json --quality full --ssaa
```

## Creating a New Delta Video

1. Copy `delta_template.json` to `docs/videos/delta_vX_Y_Z.json`.
2. Edit `clips[]` (`setup` runs unrecorded before `record_start`; `actions` record timed segments using `duration` in seconds so the same manifest works at `draft`, `hd`, `full`, and `ultra`).
3. Verify at `--quality draft`, then render `--quality full` (or archive a shorter `640x360` clip under `docs/versions/vX.Y.Z/gallery/demos/`).
