---
id: split-sky-model
title: Split procedural sky code into named source files
status: inbox
area: Rendering
size: medium
time_sensitivity: ongoing
review_by:
why_deferred:
issue:
files:
  - src/render/sky_model.cpp
  - src/render/sky_model.hpp
  - shaders/raytrace.comp
  - web/src/03-sky.js
---

The current sky implementation also contains terrain and curved-ocean logic, so the file name does not reveal where those features live. Consider separating the C++ implementation into cohesive files with names such as ocean, sky dome, and sun/event behavior. Keep build lists and CPU/GPU/Web parity checks synchronized.
