# `v0.7.0` Gallery — Intermediate Iterations

Clean intermediate milestones kept to document the progression from miniature cylinder → real Earth-scale raymarched terrain → BVH4 triangle-mesh `FarLandscapeMesh`.

## `01_v3_small_cyl_aerial_sunset.png`
![v3 miniature cylinder aerial sunset](01_v3_small_cyl_aerial_sunset.png)
- **What is shown**: Aerial sunset over the miniature `R = 2600 m` ocean cylinder prototype with an asymmetric `[-108°, +16°]` sun orbit (`76abee9`).
- **Note**: Resolved the blocked ridge and canal artifacts cleanly, but used a non-Earth-scale cylinder radius and asymmetric day/night arc.
- **Superseded by**: [`../passed/06_aerial_sunset_1800_final.png`](../passed/06_aerial_sunset_1800_final.png) (`R_earth = 6,371 km`, symmetric `±14.5°` orbit).

## `02_v3_small_cyl_aerial_midnight.png`
![v3 miniature cylinder aerial midnight](02_v3_small_cyl_aerial_midnight.png)
- **What is shown**: Aerial midnight over the miniature `R = 2600 m` cylinder prototype.
- **Note**: Captured before upgrading to true planetary radius and symmetric 50/50 day/night orbital geometry.
- **Superseded by**: [`../passed/08_aerial_midnight_0000_final.png`](../passed/08_aerial_midnight_0000_final.png).

## `03_v4_raymarched_sunrise_0600.png`
![v4 raymarched sunrise at 06:00](03_v4_raymarched_sunrise_0600.png)
- **What is shown**: Ground-level sunrise with real `6,371 km` ocean cylinder and symmetric 1 AU `±14.5°` sun orbit rendered via 96-step procedural shader raymarching (`6337ca3`).
- **Note**: Visually accurate, but costly per-pixel noise/raymarching caused `170–232 ms/frame` (~5 FPS) on Intel Iris Xe.
- **Superseded by**: [`../passed/01_sunrise_0600_final.png`](../passed/01_sunrise_0600_final.png) (BVH4 `FarLandscapeMesh`).

## `04_v4_raymarched_afternoon_1500.png`
![v4 raymarched afternoon at 15:00](04_v4_raymarched_afternoon_1500.png)
- **What is shown**: Ground-level afternoon vista using 96-step shader raymarching (`6337ca3`).
- **Superseded by**: [`../passed/02_afternoon_1500_final.png`](../passed/02_afternoon_1500_final.png) (BVH4 `FarLandscapeMesh`).

## `05_v4_raymarched_aerial_sunset.png`
![v4 raymarched aerial sunset](05_v4_raymarched_aerial_sunset.png)
- **What is shown**: Aerial sunset over the twin alpine massifs and curved sea rendered via shader raymarching (`6337ca3`).
- **Superseded by**: [`../passed/06_aerial_sunset_1800_final.png`](../passed/06_aerial_sunset_1800_final.png) (BVH4 `FarLandscapeMesh`).

## `06_v4_raymarched_tod_sheet.png`
![v4 raymarched time-of-day contact sheet](06_v4_raymarched_tod_sheet.png)
- **What is shown**: 2×2 Dawn / Noon / Sunset / Night contact sheet from the raymarched `6337ca3` build.
- **Superseded by**: [`../passed/09_tod_sheet_final.png`](../passed/09_tod_sheet_final.png) (BVH4 `FarLandscapeMesh`).
