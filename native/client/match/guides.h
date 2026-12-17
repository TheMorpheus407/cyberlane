// The first-match guides, without a page: the twin of port/client/headless/guides.ts. What game.ts does with
// game/guide/*Model.ts between the match and the screen, with the drawing taken out: which model hears of which
// order, acknowledgement and view, and which guides a frame shows (view/hud.h GuideMark).
//
// Left to the engine, which has the camera: whether the move guide's ground anchor is on the screen (moveGuide.ts),
// and which of the lane's marks is the place of its marker (laneGuidePlacement.ts). The frame lists every mark of
// the route in order, the nearest first, and after them the line that stands in when no mark can be placed.
#pragma once

#include <string>

#include "base/base.h"
#include "client/game/guide/firstProgramGuideModel.h"
#include "client/game/guide/laneGuideModel.h"
#include "client/game/guide/moveGuideModel.h"
#include "client/game/nav.h"
#include "client/game/point.h"
#include "sim/content/data.h"
#include "sim/view/types.h"

namespace cl::client {

/** The browser's storage keys of what a guide has shown before (guide/guideProgress.ts). */
inline const std::string MOVE_GUIDE_KEY = "cyberlane.guide.move.v1";
inline const std::string FIRST_CAST_GUIDE_KEY = "cyberlane.guide.firstCast.v1";

/** A step of the guides that is remembered across matches (guide/guideProgress.ts). */
class GuideProgress {
 public:
  virtual ~GuideProgress() = default;
  virtual bool completed() = 0;
  virtual void complete() = 0;
};

class Guides {
 private:
  base::Null<base::Ref<LaneGuideModel>> laneGuide;
  base::Null<FirstProgramGuideState> firstProgram;
  bool firstCastDone;
  const bool firstCastGuide;
  base::Null<base::Ref<MoveGuideModel>> moveGuide;
  const base::Ref<GuideProgress> moveProgress;
  const base::Ref<GuideProgress> firstCastProgress;
  const std::string shopKey;

 public:
  /** game.ts constructor: which guides this match has. `shopKey` is the label of the shop's key at this moment. */
  Guides(base::Ref<sim::MapData> map, sim::TeamName team, base::Ref<Nav> nav, base::Ref<GuideProgress> moveProgress,
         base::Ref<GuideProgress> firstCastProgress, std::string shopKey);

  /** game.ts onMessage, an acknowledgement. */
  void ack(double n, double applies, double seq);

  /** game.ts orderMove: a move of the player's own was given. */
  void laneOrdered(base::Ref<sim::SelfView> self);

  /** game.ts orderMove: the move was sent as command `n` and has a route. */
  void moveOrdered(double n, base::Array<double> route);

  /** game.ts onView. `previous` is the view before this one. */
  void onView(base::Null<base::Ref<sim::PlayerView>> previous, base::Ref<sim::PlayerView> view);

  /** game.ts onView: the server shows a cast of the own Operative that is not the Uplink. */
  void ownCast();

  /**
   * game.ts frame: the guides this frame shows. `position` is the own Operative as drawn, `fieldOpen` whether the
   * field is the surface (no shop, scoreboard or result), `previewSlot` the slot whose aim is drawn, or none.
   */
  base::Array<base::Json> frame(base::Ref<sim::SelfView> self, base::Ref<Point> position, bool fieldOpen, base::Null<double> previewSlot,
                                base::Fn<std::string(std::string action)> label);
};

}  // namespace cl::client
