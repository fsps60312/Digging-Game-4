# `v0.6.0` Gallery — Failed Renders

All 7 images below are recovered session verification captures (`.jpg`) showing defects caught by visual inspection and fixed before committing.

## `01_cute_sun_vista_15h_halo_ring.jpg`
![Cute sun 15h vista halo cutoff ring](01_cute_sun_vista_15h_halo_ring.jpg)
- **What is shown**: First 15:00 wide vista with the cute 3D sun.
- **Defect**: Visible circular cutoff ring where the outer golden halo gradient truncated abruptly.
- **Resolution**: Added smooth outer radial falloff (`SmoothStep(3.6f, 1.25f, rho)`). See [`../passed/03_cute_sun_vista_15h_idle_final.png`](../passed/03_cute_sun_vista_15h_idle_final.png).

## `02_cute_sun_tod_sheet_halo_ring.jpg`
![Cute sun time-of-day sheet halo ring](02_cute_sun_tod_sheet_halo_ring.jpg)
- **What is shown**: First 2×2 Dawn / Noon / Sunset / Night cute sun sheet.
- **Defect**: Same circular halo boundary ring visible around the sun across bright daytime panels.
- **Resolution**: Applied smooth radial halo fade across all 4 renderers. See [`../passed/02_cute_sun_tod_sheet_final.png`](../passed/02_cute_sun_tod_sheet_final.png).

## `03_cute_sun_expressions_mouth_overlap.jpg`
![Cute sun expressions mouth overlap](03_cute_sun_expressions_mouth_overlap.jpg)
- **What is shown**: First 2×2 cute sun expression close-up sheet.
- **Defect**: Hard halo ring plus overlapping smile and `'o'` mouth glyphs during the `CuriousTilt` expression.
- **Resolution**: Separated weights (`smile_w = 1 - SmoothStep(0.06, 0.36, mouth_o)` and `om_w = SmoothStep(0.18, 0.52, mouth_o)`). See [`../passed/01_cute_sun_expressions_final.png`](../passed/01_cute_sun_expressions_final.png).

## `04_cute_sun_react_15h_barely_turned.jpg`
![Cute sun react barely turned](04_cute_sun_react_15h_barely_turned.jpg)
- **What is shown**: Early pod-facing reaction test at 15:00.
- **Defect**: The sun turned `< 1°` toward the Pod because its initial `base_fwd` pointed nearly straight down the camera ray.
- **Resolution**: Switched to a true world-space `+Z` neutral frame and aligned `face_fwd` directly along `dir(pod.pos - sun.pos)` (`Dot > 0.999`) in `6201215`. See [`../passed/04_cute_sun_react_15h_pod_facing_final.png`](../passed/04_cute_sun_react_15h_pod_facing_final.png).

## `05_cute_sun_rocket_glow_clip.jpg`
![Rocket glow box clipping](05_cute_sun_rocket_glow_clip.jpg)
- **What is shown**: First distant Rocket Launch spectacle render.
- **Defect**: Faint tilted rectangular glow clipping around the rocket plume where the early-out bounding box cut off exponential falloff.
- **Resolution**: Widened the early-out box and multiplied glows by `SmoothStep` fades across all 4 renderers (`f14c1f8`). See [`../passed/05_cute_sun_rocket_final.png`](../passed/05_cute_sun_rocket_final.png).

## `06_cute_sun_fireworks_top_clip.jpg`
![Fireworks top-edge clip](06_cute_sun_fireworks_top_clip.jpg)
- **What is shown**: First distant Fireworks spectacle render.
- **Defect**: Upper arms of the 16-arm starburst slightly clipped against the top edge of the 16:9 frame.
- **Resolution**: Lowered burst height to `surface_y + 315 + 40 * rand` (`f14c1f8`). See [`../passed/06_cute_sun_fireworks_final.png`](../passed/06_cute_sun_fireworks_final.png).

## `07_cute_sun_meteor_glow_clip.jpg`
![Meteor glow box clipping](07_cute_sun_meteor_glow_clip.jpg)
- **What is shown**: First distant Meteor spectacle render.
- **Defect**: Faint rectangular glow-box clipping along the diagonal meteor tail.
- **Resolution**: Widened the early-out box and added `SmoothStep` tail/radial fade (`f14c1f8`). See [`../passed/07_cute_sun_meteor_final.png`](../passed/07_cute_sun_meteor_final.png).
