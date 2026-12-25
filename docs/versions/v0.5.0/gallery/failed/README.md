# `v0.5.0` Gallery — Failed Renders

Initial landscape renders that exposed vertical striping across hill and mountain silhouettes.

## `01_world_tod_sheet_v1_stripes.png`
![Time-of-day sheet v1 vertical stripes](01_world_tod_sheet_v1_stripes.png)
- **What is shown**: First 2×2 Dawn / Noon / Sunset / Night contact sheet (`--tod-sheet`).
- **Defect**: Severe vertical pillar-like striping across all distant mountain and hill layers caused by computing ridge shading gradients from the horizontal X coordinate alone.
- **Resolution**: Replaced X-only gradient shading with proper 2D ridge-normal shading. See [`../passed/01_world_tod_sheet_final.png`](../passed/01_world_tod_sheet_final.png).

## `02_world_afternoon_wide_v1_stripes.png`
![Afternoon wide v1 vertical stripes](02_world_afternoon_wide_v1_stripes.png)
- **What is shown**: First wide afternoon surface vista behind the stations.
- **Defect**: Vertical pillar striping across the entire mountain range.
- **Resolution**: Fixed ridge gradient calculation; refined further in v2 and v3. See [`../passed/02_world_afternoon_wide_final.png`](../passed/02_world_afternoon_wide_final.png).

## `03_world_sunset_ore_v1_stripes.png`
![Sunset Ore Processing Zone v1 vertical stripes](03_world_sunset_ore_v1_stripes.png)
- **What is shown**: First sunset render behind the Ore Processing Zone.
- **Defect**: Vertical ridge striping across the backlit sunset mountain layers.
- **Resolution**: Fixed ridge shading normal calculation. See [`../passed/03_world_sunset_ore_final.png`](../passed/03_world_sunset_ore_final.png).
