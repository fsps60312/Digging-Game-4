# `v0.8.0` Passed Renders

Verified final `v0.8.0` renders generated directly by `./build/make/asset_viewer --render-png` (losslessly zlib-recompressed at level 9).

## Afternoon Surface Vista (Bilinear Filtering + Sub-Pixel Jitter)
![Afternoon bilinear jitter](afternoon_bilinear_jitter.png)
- Reproduction: `./build/make/asset_viewer --asset scene-afternoon --width 640 --height 360 --render-png docs/versions/v0.8.0/gallery/passed/afternoon_bilinear_jitter.png`
- Verifies bilinear terrain/livery texture sampling, sub-pixel jitter antialiasing, and surface stations against the arbitrary-X far landscape.

## Far-X Positive Aerial Terrain (`x = +120,000`)
![Far-X positive +120000](far_x_positive_120k.png)
- Reproduction: `./build/make/asset_viewer --asset scene-far-x-aerial --width 640 --height 360 --render-png docs/versions/v0.8.0/gallery/passed/far_x_positive_120k.png`
- Verifies non-repeating 64-bit coordinate-safe 6-landform terrain streaming at `x = +120,000 m`.

## Far-X Negative Coast (`x = -85,000`)
![Far-X negative -85000](far_x_negative_85k.png)
- Reproduction: `./build/make/asset_viewer --asset scene-far-x-negative --width 640 --height 360 --render-png docs/versions/v0.8.0/gallery/passed/far_x_negative_85k.png`
- Verifies non-repeating negative-X coastal terrain and curved ocean horizon at `x = -85,000 m`.

## Cute Sun Virtual Look-At (`scene-sun-react`)
![Cute sun virtual look-at](cute_sun_virtual_lookat.png)
- Reproduction: `./build/make/asset_viewer --asset scene-sun-react --width 640 --height 360 --render-png docs/versions/v0.8.0/gallery/passed/cute_sun_virtual_lookat.png`
- Verifies screen-consistent virtual sun position (`sky::ComputeVirtualSunPosition`) driving natural visible head tracking toward the Pod.
