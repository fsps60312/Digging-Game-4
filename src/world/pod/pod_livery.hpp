#pragma once

#include "render/render_scene.hpp"
#include "world/pod/pod_controls.hpp"

namespace dg4 {

const char* PodLiveryName(PodLivery livery);

// Registers (or updates in-place) all procedural livery textures and coordinated PBR-style
// Blinn-Phong materials for the Pod hull, roof arch, headlights, propeller, drill, and tracks.
void ApplyPodLivery(RenderScene& scene, PodLivery livery, PodMaterialIds& out_mtls);

} // namespace dg4
