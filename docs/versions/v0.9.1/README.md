# Digging Game 4 — `v0.9.1`

**Release Date**: 2026-12-26  
**Commit Range**: `e16e57b`..`2eb5eb1`  
**Git Tag**: `v0.9.1` (`HEAD` after release commit)  
**Changelog**: [`CHANGELOG.md`](CHANGELOG.md)  
**Gallery**: None — performance, diagnostics, and UX patch release with no visual asset changes.

## Overview

A focused performance, diagnostics, and usability patch release for both native and WebAssembly/WebGPU builds. Eliminates per-node heap churn in `BVHBuilder`, compiles WASM with `-O2`, ports the transposed 2 KB workgroup SLM short-stack to WebGPU WGSL (~2.8× faster browser FPS and ~3× faster WASM BVH build on Intel Iris Xe), adds live diagnostic logging/export with auto-update & auto-scroll in the web preview, adds a battery-saver pause toggle, fixes startup `W/A/S/D` focus, splits game/sun pause keys (`P` vs `\`), and displays live `WxH` resolution in all native window titles.

## Highlights

- **Web diagnostic log capture, export & live auto-scroll** (`e16e57b`, `2eb5eb1`):
  - Added `Dg4Logger` ring buffer with 200 pinned boot entries, native C++ WASM `stdout` log forwarding (`src/core/log.cpp` + WASI `fd_write`/`fd_fdstat_get`), WebGPU/WebGL2 adapter/shader/context diagnostics, `[PERF]`/`[STALL]`/`[CRASH]` telemetry, and Download/Copy/Clear UI (`#dg4-log-btn`, `#dg4-log-panel`).
  - Added `Dg4Logger.onChange` coalesced (`100 ms`) live auto-update and auto-scroll while the log panel is open (pauses auto-scroll when scrolled up to inspect earlier lines).
- **Battery-saver pause toggle & startup keyboard focus fix** (`2a6d4cf`):
  - Added `#dg4-power` pause toggle (`cancelAnimationFrame`, `visibilitychange` auto-suspend, on-demand `renderOnce()`) so paused web previews consume zero CPU/GPU.
  - Fixed first-startup `W/A/S/D` unresponsiveness with early `focus`/`blur` listeners, `document.activeElement === stage` tracking, and `focusStage()`.
- **Consistent pause keybindings across native and web** (`9cf5243`):
  - Reserved `P` for pausing/resuming the game and moved sun-cycle pause to `\` (`Key::Backslash` / `"Backslash"`).
- **BVH, WASM & WebGPU ray-tracing optimizations** (`f5fd6e9`):
  - Refactored `BVHBuilder::Build()` to reuse `ref_stack_` / `scratch_left_` / `scratch_right_` buffers with single-pass 3-axis object binning and in-place Hoare partitioning (eliminates ~8,100 heap allocations/frame).
  - Switched `dg4_engine.wasm` compilation from `-Oz` to `-O2`.
  - Ported the transposed 2 KB `var<workgroup>` SLM short-stack (`s_stack[4][64]`, `s_stack_aux[4][64]`) into WebGPU WGSL to avoid Intel Gen-12LP register spilling.
  - Added per-phase CPU timing (`adv=`, `bvh=`, `sub=`) to web `[PERF]` and `[STALL]` logs.
- **Native window title resolution** (`2eb5eb1`):
  - Displayed live `%dx%d` viewport resolution right after FPS across `digging_game`, `asset_viewer`, and `physics_visualizer` (also automatically included in native `[PERF]` logs).
