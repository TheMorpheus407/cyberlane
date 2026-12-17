/**
 * Unit body declarations from Figures.md section 3, with unit behaviour from section 6.
 * Browser sources: packages/client/src/game/units.ts and
 * packages/client/src/game/unitAnim.ts.
 */
#pragma once
#include "CoreMinimal.h"
#include "Bodies/Body.h"

namespace cl::view {
struct Entity;
struct Frame;
}  // namespace cl::view

/** One drawn unit on the map, covering Drones, neutrals, the Wrecker, the Relay and sensors. */
class FCyberlaneUnitBody : public FCyberlaneBody {
public:
  /** Creates the unit with its model, scale, rim and ring. */
  using FCyberlaneBody::FCyberlaneBody;

  /** Places the unit and updates its clip and look from the frame. Now is display time in seconds,
   * and DeltaSeconds is the elapsed display time in seconds since the previous frame. */
  void Apply(const cl::view::Entity& Entity, const cl::view::Frame& Frame, double Now, float DeltaSeconds);
};
