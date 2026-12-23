---
name: wsl-verify-and-windows-debug
description: >-
  Use this skill when building and running headless verification tests in WSL,
  checking Windows MSVC/CMake portability, or diagnosing a Windows runtime issue,
  freeze, shader error, or crash using digging_game.log.
---

# WSL Self-Verification & Windows Debugging Runbook

Digging Game 4 uses **WSL/Linux (`Makefile`)** for AI build/test self-verification and **Windows (Visual Studio 2026 / CMake)** for interactive OpenGL 4.3 preview.

## 1. WSL Build & Headless Self-Verification

Run from the repository root:

```bash
make -j4 && make test
```

Verify:
1. Zero warnings under `-std=c++23 -O2 -Wall -Wextra -Wpedantic` for `digging_game`, `physics_visualizer`, and `dg4_tests`.
2. `ALL HEADLESS TESTS PASSED!` (math/FP16, 16 PNGs + `GasStation.obj`, SBVH/SAH BVH4 ray parity, 4-phase adaptive physics + digging + genuine 3D `Gravel`/`Fume`).
3. Keep `CMakeLists.txt` and `Makefile` in lockstep whenever adding/removing `.cpp` files.

## 2. Windows MSVC Portability Audit (Before Handing Off to Windows)

Because `window_win32.cpp` is skipped on Linux, check these before asking the user to test on Windows:
1. Explicit STL includes (`<algorithm>`, `<cmath>`, `<cstdint>`, `<cfloat>`, `<cstring>`, `<filesystem>`) in every `.cpp`/`.hpp` that uses them.
2. In `src/platform/window_win32.cpp` and `src/render/gl_loader.hpp`: ensure `WIN32_LEAN_AND_MEAN` and `NOMINMAX` are defined before `<windows.h>`, and `<windows.h>` precedes `<GL/gl.h>`.
3. Verify `Key` enum changes are mapped in both `window_win32.cpp` and `window_x11.cpp`.

## 3. Diagnosing Windows Runtime Issues via `digging_game.log`

Read `digging_game.log` at the repository root and inspect tags in order:

- **`[BOOT]`**: Check `Platform`, `Build` (confirm `Release`, not `Debug`, for performance issues), `CWD`, `Resolved root`, `Assets`, `Shaders`.
- **`[WIN32]` / `[WGL]`**: Check `ChoosePixelFormatARB`, `CreateContextAttribsARB`, `SwapIntervalEXT`, pixel format, and any `GetLastError=` value. Watch for `WM_ENTERSIZEMOVE` / `WM_EXITSIZEMOVE` (window drag pause vs real stall).
- **`[GL]` / `[GL_DBG]`**: Check `Version` (must be `>= 4.3`), `Renderer` (e.g. Intel Iris Xe), `glGetError`, and missing function pointers.
- **`[SHADER]`**: Check GLSL compile/link info logs.
- **`[ASSET]`**: Check failed texture/OBJ paths or fallback checkerboards.
- **`[STALL]`**: Fired automatically on any frame `> 100 ms`. Compare `poll / phys / extract / render / swap` ms:
  - High `render` or `swap` + high `fume3d`/`tris` -> GPU translucency overdraw / TDR risk in `shaders/raytrace.comp`.
  - High `phys` + `substeps=50` -> adaptive `dt` collapse in rigid body / gear suspension.
  - High `poll` -> Win32 modal loop (window resize/drag) or message pump stall.
- **`[PERF]`**: 1 Hz telemetry (`ms`, `FPS`, `tris`, `BVH4`, `substeps`, `pod` pos/vel, `ground`, `dig`, `gravel3d`, `fume3d`).
- **`[CRASH]`**: Uncaught C++ exception or Win32 SEH fault code/address flushed before termination.
