---
description: Native Win32/WGL and Linux X11/GLX windowing and input abstraction rules in src/platform/.
---

# `src/platform/` — Native OS Window & Input Abstraction

Part of `dg4_platform`. Replaces GLFW with zero-dependency OS backends behind `PlatformWindow` (`window.hpp`) and `InputState` (`input.hpp`).

## Files

- `input.hpp`: OS-independent `Key` enum and `InputState` (`IsDown`, `WasPressed`, `CursorPos`, `ClearKeys`).
- `window.hpp`: Pimpl `PlatformWindow` interface (`Create`, `Destroy`, `PollEvents`, `SwapBuffers`, `ConsumeResized`, `SetTitle`).
- `window_win32.cpp`: Win32 + WGL backend (`#if defined(_WIN32)`). Bootstraps a dummy WGL context to load `wglChoosePixelFormatARB`, `wglCreateContextAttribsARB`, and `wglSwapIntervalEXT`, then creates an OpenGL 4.3 Core window.
- `window_x11.cpp`: Linux X11 + GLX backend (`#if defined(__linux__)`). Requests an OpenGL 4.3 Core context via `glXCreateContextAttribsARB` and filters synthetic X11 key-repeat release events.

## Dual-Backend Parity Rules

- Whenever adding a new `Key`, input feature (e.g., mouse buttons, scroll wheel), or `WindowConfig` option, update **both** `window_win32.cpp` and `window_x11.cpp` in the same change.
- Always clear held keys on focus loss (`WM_KILLFOCUS` / `FocusOut`) so keys never stick after Alt-Tab.
- Log window creation steps, chosen pixel format, resize/move modal loops (`WM_ENTERSIZEMOVE`/`WM_EXITSIZEMOVE`), and Win32 `GetLastError()` codes via `DG4_LOG_*`.
- Never include simulation or OpenGL renderer headers here; keep `dg4_platform` lightweight so standalone asset viewers can reuse it directly.
