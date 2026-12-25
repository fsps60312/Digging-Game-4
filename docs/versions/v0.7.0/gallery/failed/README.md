# `v0.7.0` Gallery — Failed Renders

Early curved-ocean terrain prototypes that exposed blocked sunrise/sunset sightlines and an artificial rectangular canal cut.

## `01_v1_blocked_sunrise_0600.png`
![v1 blocked sunrise at 06:00](01_v1_blocked_sunrise_0600.png)
- **What is shown**: First curved-ocean prototype rendered at ground level at `06:00`.
- **Defect**: A continuous coastal mountain wall completely blocked both the curved ocean horizon and the rising sun from the player's viewpoint.
- **Resolution**: Repositioned mountain massifs to twin peaks flanking coastal sunrise/sunset bays (`6337ca3`). See [`../passed/01_sunrise_0600_final.png`](../passed/01_sunrise_0600_final.png).

## `02_v1_blocked_sunset_1800.png`
![v1 blocked sunset at 18:00](02_v1_blocked_sunset_1800.png)
- **What is shown**: First prototype rendered at ground level at `18:00`.
- **Defect**: The same solid ridge wall completely hid the setting sun and curved ocean surface at sunset.
- **Resolution**: Opened coastal bays at `x ≈ ±117` (`az = ±14.2°`) so sunrise and sunset sit clearly above the ocean horizon (`6337ca3`). See [`../passed/03_sunset_1800_final.png`](../passed/03_sunset_1800_final.png).

## `03_v1_blocked_aerial_sunset.png`
![v1 blocked aerial sunset](03_v1_blocked_aerial_sunset.png)
- **What is shown**: Aerial view of the first terrain layout at `18:00`.
- **Defect**: Reveals the uninterrupted ridge wall spanning the horizon, leaving only a tiny high notch peeking at the sea.
- **Resolution**: Replaced with twin snow-capped alpine massifs (`x ≈ ±235`) and a modest central headland (`x ≈ -6`). See [`../passed/06_aerial_sunset_1800_final.png`](../passed/06_aerial_sunset_1800_final.png).

## `04_v2_canal_sunset_1800.png`
![v2 canal sunset at 18:00](04_v2_canal_sunset_1800.png)
- **What is shown**: Second prototype after carving a narrow central slot through the coastal ridge.
- **Defect**: Exposed only a thin pink ocean sliver behind the hospital and a tiny sliver of the setting sun clipped on the far right edge.
- **Resolution**: Replaced the narrow slot cut with wide natural coastal bays framing the symmetric `±14.5°` sunrise/sunset path (`6337ca3`). See [`../passed/03_sunset_1800_final.png`](../passed/03_sunset_1800_final.png).

## `05_v2_canal_aerial_sunset.png`
![v2 canal aerial sunset](05_v2_canal_aerial_sunset.png)
- **What is shown**: Aerial view of the narrow-slot prototype at `18:00`.
- **Defect**: Clearly exposes an unnatural, rectangular swimming-pool-like canal punched between steep straight mountain walls.
- **Resolution**: Replaced with organic twin alpine massifs sloping smoothly into open coastal bays (`6337ca3`). See [`../passed/06_aerial_sunset_1800_final.png`](../passed/06_aerial_sunset_1800_final.png).
