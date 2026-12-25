#pragma once

#include "tools/physics_visualizer/scenarios/scenario.hpp"

namespace dg4 {
namespace scenarios {

// Each scenario lives in its own isolated .cpp file under src/tools/physics_visualizer/scenarios/cases/
// so adding a new scenario never modifies existing scenario implementations.
PhysicsScenario MakeDropSettleScenario();
PhysicsScenario MakeTiltedRecoveryScenario();
PhysicsScenario MakeTrackDriveScenario();
PhysicsScenario MakeSeamDigScenario();
PhysicsScenario MakeHorizontalDigScenario();
PhysicsScenario MakeHoverSlalomScenario();
PhysicsScenario MakeWallImpactScenario();
PhysicsScenario MakeParticleChamberScenario();
PhysicsScenario MakeCornerEdgePokeScenario();
PhysicsScenario MakeGearCornerStepScenario();
PhysicsScenario MakeSpinningRicochetScenario();
PhysicsScenario MakeHypersonicImpactScenario();
PhysicsScenario MakeHighSpeedGapJumpScenario();
PhysicsScenario MakeHighSpeedDropScenario();
PhysicsScenario MakeHighSpeedCornerDropScenario();
PhysicsScenario MakeDiagonalCeilingImpactScenario();
PhysicsScenario MakeUpwardCornerWedgeScenario();
PhysicsScenario MakeCeilingSlideSteerScenario();

} // namespace scenarios
} // namespace dg4
