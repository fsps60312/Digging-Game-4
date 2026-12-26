# `src/apps/demo_recorder/` — Unified Headless Agent Interface & MP4 Recorder

Builds the zero-GL, zero-OS-dependency **`dg4_agent`** executable providing a two-way NDJSON control interface (`--agent`) and deterministic `.jsonl` storyboard playback (`--script`) across all three engine modes:

- **`game`**: Full Digging Game 4 `World` + `CameraController` + `Pod`.
- **`physics`**: `ScenarioRunner` + genuine 3D `PhysicsDebugOverlay` (all 18 physics scenarios).
- **`asset`**: `StudioScene` + `AssetCatalog` + `WorldScenarioSession` (all 43 verified assets & vistas).

Frames are ray-traced via `CpuRaytracer` (matching `shaders/raytrace.comp` BVH4 parity) and streamed directly to system `ffmpeg` (`libx264`, `yuv420p`, `+faststart`) via `VideoRecorder`, or exported as lossless PNG frame sequences (`frames_dir`).

## Files

- `agent_session.hpp` / `agent_session.cpp`: Compact zero-dep JSON parser/serializer and `AgentSession` controller.
- `main.cpp`: CLI entrypoint (`--agent`, `--script <file.jsonl>`, `--assets <dir>`, `--version`, `--help`).
- `README.md`: This directory guide.
