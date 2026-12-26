---
description: 3D boundary Danger Sign model and materials in assets/models/danger_sign/.
---

# `assets/models/danger_sign/` — 3D Boundary Danger Sign

- `DangerSign.obj` & `DangerSign.mtl`: Multi-material 3D roadside warning sign placed at both outer ends of the Digging Game 2 main map (`gx = -51` / `x = -303.0` and `gx = +50` / `x = +303.0`, `y = -24.0`, `z = -5.0`, angled `±10°` inward toward the playable zone).
- Geometry features a stepped concrete plinth, bolted dark steel post flanges, twin smooth-normal steel posts with rear A-frame bracing, a lower hazard barricade rail with 3D diagonal yellow/black stripes, a red `"DANGER"` plate with extruded 3D white block lettering, a chamfered red/yellow warning triangle with a 3D exclamation mark, and twin post-top amber caution beacons.
- Base rests at `y = 0.0`, centered at `x = 0.0`, front facing `+Z` (`~6.0 × 8.75 × 2.0` world units), strict outward CCW triangle winding.
- 10 materials: `concrete_base`, `steel_post`, `steel_dark`, `steel_bolt`, `sign_back`, `sign_red`, `sign_yellow`, `sign_black`, `sign_white`, `beacon_amber`.
- Auto-discovered by `asset_viewer` (`--asset dangersign`) and verified by `asset_viewer --headless` and `tests/test_assets.cpp`.
