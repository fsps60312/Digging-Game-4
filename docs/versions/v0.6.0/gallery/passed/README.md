# `v0.6.0` Gallery — Passed Renders

Verified final lossless PNG renders matching `v0.6.0` (`f14c1f8`).

## `01_cute_sun_expressions_final.png`
![Cute sun expressions final](01_cute_sun_expressions_final.png)
- **What is shown**: 2×2 close-up contact sheet showing crisp SDF kawaii facial expressions (`HappySquint`, `CuriousTilt`, `PlayfulWink`, `SurprisedOoh`) with smooth halo falloff and clean mouth separation.
- **Command**: `./build/make/asset_viewer --world-png cute_sun_expressions.png --sun-sheet`

## `02_cute_sun_tod_sheet_final.png`
![Cute sun time-of-day sheet final](02_cute_sun_tod_sheet_final.png)
- **What is shown**: 2×2 Dawn / Noon / Sunset / Night sky contact sheet with the cute 3D sun smoothly transitioning across the day/night cycle and zero halo cutoff ring.
- **Command**: `./build/make/asset_viewer --world-png cute_sun_tod_sheet.png --tod-sheet`

## `03_cute_sun_vista_15h_idle_final.png`
![Cute sun 15h idle vista final](03_cute_sun_vista_15h_idle_final.png)
- **What is shown**: 15:00 idle surface vista with the sun relaxed and facing forward independently of the Pod.
- **Command**: `./build/make/asset_viewer --world-png cute_sun_vista_15h.png --time 15`

## `04_cute_sun_react_15h_pod_facing_final.png`
![Cute sun 15h pod-facing reaction final](04_cute_sun_react_15h_pod_facing_final.png)
- **What is shown**: 15:00 reactive vista showing the cute 3D sun visibly turning toward the Pod with `face_fwd` aligned directly along `dir(pod.pos - sun.pos)` (`Dot > 0.999`).
- **Command**: `./build/make/asset_viewer --world-png cute_sun_react_15h.png --time 15 --sun-react`

## `05_cute_sun_rocket_final.png`
![Cute sun watching distant rocket launch](05_cute_sun_rocket_final.png)
- **What is shown**: Distant **Rocket Launch** spectacle behind the alpine ridges with smooth plume glow (zero rectangular clipping) and the sun turned left in awe (`'o'`).
- **Command**: `./build/make/asset_viewer --world-png cute_sun_rocket.png --time 15 --sky-event rocket`

## `06_cute_sun_fireworks_final.png`
![Cute sun watching distant fireworks](06_cute_sun_fireworks_final.png)
- **What is shown**: Distant **Fireworks** spectacle with the full 16-arm starburst cleanly framed unclipped inside the 16:9 top edge while the sun watches left.
- **Command**: `./build/make/asset_viewer --world-png cute_sun_fireworks.png --time 15 --sky-event fireworks`

## `07_cute_sun_meteor_final.png`
![Cute sun watching distant meteor](07_cute_sun_meteor_final.png)
- **What is shown**: Distant **Meteor** streaking across the sky with smooth radial/tail falloff (zero glow-box clipping) as the sun tracks it.
- **Command**: `./build/make/asset_viewer --world-png cute_sun_meteor.png --time 15 --sky-event meteor`
