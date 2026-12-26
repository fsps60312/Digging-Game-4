# `v0.9.0` Failed Renders

No failed PNG renders were archived in this release cycle.

## Tuning Issue Caught via Video Verification
- **Sandwiched traffic cone vertical recoil (`0d7d2d4`)**: During initial smash MP4 verification, cones pinched between the ground and the Pod's tracks applied full upward PGS recoil impulses to the Pod, slightly lifting and bogging down the rig. Scaled horizontal recoil to `0.15x` (clamped `±0.35`) and removed vertical wedge lift in `src/world/props/traffic_cone_system.cpp` so plastic cones scatter while the steel Pod stays planted.
