# `v0.4.0` Gallery — Failed Renders

These renders exposed concrete geometry or lighting bugs caught during visual inspection and resolved prior to tagging `v0.4.0`.

## `01_pod_gear_zfighting.png`
![Pod v1 gear z-fighting](01_pod_gear_zfighting.png)
- **What is shown**: First 2×2 multi-angle quad-view of the articulated Pod (`--asset pod --views`).
- **Defect**: Coplanar z-fighting pie-slice artifact on the golden track gears and overly bright studio lighting exposure.
- **Resolution**: Offset gear hub/cap faces to eliminate coplanar overlap and rebalanced studio lighting. See [`../passed/01_pod_final.png`](../passed/01_pod_final.png).

## `02_upgrade_transom_clip.png`
![Upgrade Plant v1 transom clip](02_upgrade_transom_clip.png)
- **What is shown**: First 2×2 quad-view of the Upgrade Plant station model.
- **Defect**: Misplaced circular transom arch intersected the doorway signage above the entrance.
- **Resolution**: Repositioned the transom geometry clear of the signage frame and adjusted studio lighting. See [`../passed/07_upgrade_final.png`](../passed/07_upgrade_final.png).

## `03_maintenance_v1_lighting_overlap.png`
![Maintenance Plant v1 lighting and overlap](03_maintenance_v1_lighting_overlap.png)
- **What is shown**: First 2×2 quad-view of the Maintenance Plant station model.
- **Defect**: Initial studio lighting blowout and doorway geometry overlap.
- **Resolution**: Rebalanced studio lights and rebuilt doorway trim. Exposed a secondary glass-plane intersection captured in `04_maintenance_v2_door_glass_overlap.png`.

## `04_maintenance_v2_door_glass_overlap.png`
![Maintenance Plant v2 door glass overlap](04_maintenance_v2_door_glass_overlap.png)
- **What is shown**: Second pass of the Maintenance Plant station model after lighting rebalance.
- **Defect**: Door frame geometry still intersected the recessed window glass plane, producing depth-sorting overlap.
- **Resolution**: Adjusted the door glass Z-depth cleanly behind the frame plane. See [`../passed/06_maintenance_final.png`](../passed/06_maintenance_final.png).
