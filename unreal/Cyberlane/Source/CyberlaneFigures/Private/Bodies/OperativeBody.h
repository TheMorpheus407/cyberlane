/**
 * One Operative on the map, as specified in docs/unreal/modules/Figures.md section 4.8.
 * Browser references: packages/client/src/game/figures.ts and
 * packages/client/src/game/units.ts (lines 670-716).
 */
#pragma once

#include "CoreMinimal.h"
#include "Bodies/Body.h"

namespace cl::view {
struct Entity;
struct Frame;
}  // namespace cl::view

/** The delivered Operative mesh with its Chassis scale, team ring, contact shadow and materials. */
class FCyberlaneOperativeBody : public FCyberlaneBody {
public:
  /** Creates the drawn body with its model, scale and look. */
  using FCyberlaneBody::FCyberlaneBody;

  /** Places and animates the Operative and updates its look from the frame.
   * Now is the display clock in seconds, and DeltaSeconds is the frame step in seconds. */
  void Apply(const cl::view::Entity& Entity, const cl::view::Frame& Frame, double Now, float DeltaSeconds);

private:
  float CurrentLedMultiplier = 1.0f;
};
