## [0.9.1] - 2026-12-26

### Added
- Web diagnostic log capture and export UI (`Dg4Logger` ring buffer with 200 pinned boot entries, WASM `stdout` forwarding via `src/core/log.cpp` and WASI `fd_write`/`fd_fdstat_get`, WebGPU/WebGL2 adapter/shader/context diagnostics, `[PERF]`/`[STALL]`/`[CRASH]` telemetry, and Download/Copy/Clear panel `#dg4-log-panel`) (`e16e57b`).
- Zero-CPU/GPU battery-saver pause toggle (`#dg4-power`, `cancelAnimationFrame`, `visibilitychange` auto-suspend, on-demand `renderOnce()`) in the web preview (`2a6d4cf`).
- Per-phase frame timing (`adv=`, `bvh=`, `sub=`) in web `[PERF]` summaries and `[STALL]` warnings (`f5fd6e9`).
- Live `%dx%d` viewport resolution display in native window titles for `digging_game`, `asset_viewer`, and `physics_visualizer` (and native `[PERF]` log lines) (`2eb5eb1`).
- `Dg4Logger.onChange` hook with `100 ms` coalesced live auto-update and auto-scroll in the web log panel while open (preserving scroll position if scrolled up) (`2eb5eb1`).

### Changed
- Reserved `P` for pausing/resuming the game and moved sun-cycle pause to `\` (`Key::Backslash` / `"Backslash"`) across native and web (`9cf5243`).

### Fixed
- Fixed first-startup `W/A/S/D` focus bug in the web preview by tracking `document.activeElement === stage`, attaching early `focus`/`blur` listeners, and calling `focusStage()` on load (`2a6d4cf`).

### Performance
- Refactored `BVHBuilder::Build()` to eliminate ~8,100 per-frame heap allocations using reusable `ref_stack_` / `scratch_left_` / `scratch_right_` buffers, incremental `bvh2_nodes_` growth, single-pass 3-axis object binning, and in-place Hoare partitioning (`46.67 ms -> 24.60 ms` native `sbvh=1`, `34.68 ms -> 23.23 ms` native `sbvh=0`) (`f5fd6e9`).
- Switched `build/wasm/dg4_engine.wasm` compilation from `-Oz` to `-O2` (combined with in-place BVH: WASM `dg4_build_frame` `51.04 ms -> 32.18 ms` headless / `~51 ms -> 17.0 ms` avg in Edge on Intel Iris Xe; `dg4_init` `635.4 ms -> 291.7 ms`) (`f5fd6e9`).
- Ported the transposed 2 KB `var<workgroup>` SLM short-stack (`s_stack[4][64]`, `s_stack_aux[4][64]`) into WebGPU WGSL (`web/src/06-renderer-webgpu.js`) to eliminate Intel Gen-12LP thread-local register spilling (`f5fd6e9`).
- Compacted WebGPU uniform packing via `Float32Array.set()` while keeping the JS + `cpp2js.js` maintenance surface under `105 KB` (`f5fd6e9`).
