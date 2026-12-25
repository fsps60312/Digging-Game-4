---
description: C++23 coding standards, module boundaries, and cross-compiler hygiene for src/.
---

# `src/` — Engine & Application Source

## Module Layering Rules

Never introduce reverse dependencies across layers:

| Subdirectory | Library | Allowed Dependencies | Forbidden |
| :--- | :--- | :--- | :--- |
| `core/` | `dg4_core` | C++23 STL (+ Win32/POSIX only in `log.cpp`) | GL, X11, simulation, rendering |
| `assets/` | `dg4_core` | `core/` | GL, platform, simulation |
| `platform/` | `dg4_platform` | `core/`, Win32/WGL or X11/GLX | `render/`, `world/`, `physics/` |
| `physics/` | `dg4_sim` | `core/` | GL, platform input, `render/`, `world/` |
| `render/` (CPU) | `dg4_render_cpu` | `core/`, `assets/` | GL, platform, `world/` |
| `render/` (GL) | `dg4_render_gl` | `dg4_render_cpu`, `dg4_platform`, GL 4.3 | `world/`, `physics/`, `apps/` |
| `world/` | `dg4_sim` | `core/`, `assets/`, `physics/`, `dg4_render_cpu` | GL, `platform/window`, `apps/` |
| `apps/*` | `digging_game`, `asset_viewer`, `physics_visualizer` | All libraries (no cross-app includes) | — |

## Compiler & Portability Rules

- Code must compile cleanly with **zero warnings** on both:
  - GCC/Clang: `-std=c++23 -O2 -Wall -Wextra -Wpedantic` (note: WSL default GCC 11.4 may lack late C++23 headers like `<print>`/`<expected>`; verify in WSL before using new C++23 STL headers)
  - MSVC (VS 2026): `/std:c++23preview` (via CMake `CMAKE_CXX_STANDARD 23`) `/W4`
- Always explicitly `#include` headers you use (`<algorithm>`, `<cmath>`, `<cstdint>`, `<cfloat>`, etc.) — GCC transitively includes some STL headers that MSVC does not.
- Always use RAII (`std::unique_ptr`, value types, destructors freeing GL/OS handles); never use raw owning `new`/`delete`.
- Use `DG4_LOG_*` (`core/log.hpp`) instead of raw `std::cout`/`std::cerr` in engine code so messages land in `digging_game.log` and Visual Studio Output.
