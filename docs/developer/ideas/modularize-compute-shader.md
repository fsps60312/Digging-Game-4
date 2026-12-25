---
id: modularize-compute-shader
title: Split the compute shader into named modules
status: inbox
area: Shaders
size: medium
time_sensitivity: ongoing
review_by:
why_deferred:
issue:
files:
  - shaders/raytrace.comp
  - src/render/shader.cpp
  - tests/test_perf_budget.cpp
---

The single compute shader contains several distinct areas, including BVH traversal, shading, the curved ocean, and the sky dome. Explore a small dependency-free include-expansion step so the source can be organized into named GLSL modules while compiling into one shader. Preserve GLSL 4.3 compatibility, useful compiler line numbers, SSBO layouts, and shader complexity checks.
