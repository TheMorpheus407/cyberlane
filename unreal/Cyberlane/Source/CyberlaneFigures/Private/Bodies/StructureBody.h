/**
 * One structure on the map, from docs/unreal/modules/Figures.md, §3 Declarations and §7 Structures.
 * Browser references: packages/client/src/game/structureModels.ts,
 * packages/client/src/game/structureDirector.ts and
 * packages/client/src/game/units.ts (lines 946–1105).
 */
#pragma once

#include "CoreMinimal.h"
#include "Bodies/Body.h"

namespace cl::view {
/** A structure as seen by the viewer's team. */
struct Structure;
/** The match as shown at the view's display time. */
struct Frame;
}  // namespace cl::view

/** A Node, Gate or Core at its structure scale, with aim, state clips and lights. */
class FCyberlaneStructureBody : public FCyberlaneBody {
public:
  /** Creates the body with its model, scale and team colour. */
  using FCyberlaneBody::FCyberlaneBody;

  /** Places the structure and updates aim, state clips and lights. Now is display time in seconds,
   *  and DeltaSeconds is the elapsed display time in seconds since the previous frame. */
  void Apply(const cl::view::Structure& Structure, const cl::view::Frame& Frame, double Now, float DeltaSeconds);
};
