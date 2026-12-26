# `v0.9.0` Passed Renders

Verified final `v0.9.0` renders generated directly by `./build/make/asset_viewer` (losslessly zlib-recompressed at level 9).

## Danger Sign 4-View Studio Sheet (`dangersign`)
![Danger Sign 4-view studio sheet](danger_sign_views.png)
- Reproduction: `./build/make/asset_viewer --asset dangersign --render-png docs/versions/v0.9.0/gallery/passed/danger_sign_views.png --views --ssaa --width 960 --height 720`
- Verifies all 10 materials, extruded `"DANGER"` lettering, chamfered red/yellow warning triangle + `!`, diagonal hazard stripes, twin amber beacons, and intact rear A-frame bracing.

## Right Map Boundary Vista (`x = +314.0`)
![Right boundary Danger Sign, cones, and L-shaped guardrail](boundary_right_vista.png)
- Reproduction: `./build/make/asset_viewer --world-png docs/versions/v0.9.0/gallery/passed/boundary_right_vista.png --time 15.0 --cam-x 314.0 --cam-y -10.0 --cam-z 34.0 --look-y-offset -8.0 --width 800 --height 450`
- Verifies the right Danger Sign (`x = +303.0`), 5 staggered 3D traffic cones (`x = +307.5..+319.5`), and the L-shaped steel guardrail turning 90° across the road at `x = +324.0`.

## Left Map Boundary Vista (`x = -314.0`)
![Left boundary Danger Sign, cones, and L-shaped guardrail](boundary_left_vista.png)
- Reproduction: `./build/make/asset_viewer --world-png docs/versions/v0.9.0/gallery/passed/boundary_left_vista.png --time 15.0 --cam-x -314.0 --cam-y -10.0 --cam-z 34.0 --look-y-offset -8.0 --width 800 --height 450`
- Verifies mirror symmetry on the left end: Danger Sign (`x = -303.0`), 5 traffic cones (`x = -307.5..-319.5`), and the L-shaped guardrail turning 90° across the road at `x = -324.0`.
