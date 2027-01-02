// A view that comes late: what is drawn in the gap, and the way back to what the view says.
//
// Past the newest view everything but the own Operative would stand still until the next one. Instead what was on its
// way goes on along its last step for up to 100 ms, slowing down over the last third. When the view comes, the
// difference to where the unit really was fades out within 100 ms, so that nothing jumps. Only places are carried on:
// health, deaths and every other event wait for the view that tells them.
#pragma once

#include "base/base.h"
#include "client/game/nav.h"
#include "client/game/timeline.h"
#include "sim/view/types.h"

namespace cl::client {

class LateViews {
 private:
  /** Ticks per step of `carried`, or the difference to fade out, in metres. */
  struct Way {
    double x;
    double y;
  };
  CL_FIELDS(Way, x, y);

  const base::Ref<Nav> nav;
  const double rate;
  /** The view after which nothing had come yet in the last frame, that frame's tick and the places it drew. */
  base::Null<base::Ref<sim::PlayerView>> waitedAfter = base::none;
  double waitedAt = 0;
  const base::Map<double, base::Ref<Way>> drawn = {};
  /** Metres per tick of what goes on past the view `carriedFrom`. */
  base::Null<base::Ref<sim::PlayerView>> carriedFrom = base::none;
  const base::Map<double, base::Ref<Way>> carried = {};
  /** Drawn place minus the real one when the view came at the tick `fadesFrom`. */
  const base::Map<double, base::Ref<Way>> faded = {};
  double fadesFrom = 0;

 public:
  LateViews(base::Ref<Nav> nav, double tickRate);

  /** What is drawn at `tick`; empty until the first view arrived. `self` is the own Operative, which is left alone. */
  base::Array<base::Ref<EntityState>> draw(base::Ref<Timeline> timeline, double tick, double self);

 private:
  base::Array<base::Ref<EntityState>> places(base::Ref<Timeline> timeline, double tick, double self);

  /** Works out what goes on past `view`, the newest one, `before` being the one before it. */
  void carryFrom(base::Ref<sim::PlayerView> view, base::Null<base::Ref<sim::PlayerView>> before, double self);

  /** Metres per tick in which `e` goes on, or null if it stays where it is. */
  base::Null<base::Ref<Way>> wayOn(base::Ref<sim::EntityView> e, base::Ref<sim::PlayerView> view, base::Null<base::Ref<sim::PlayerView>> before);
};

}  // namespace cl::client
