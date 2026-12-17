// When MERIDIAN says "Your Relay is contested" (pure). The view names a capturing team both while its progress
// rises and while it runs back to zero with nobody at the mast, and the call came on that, too: it was heard
// while the progress bar sank back to 0 without a capture.
// So the call belongs to the moment an enemy's progress on the own Relay starts to rise, once per attempt; an
// attempt ends when the progress is gone, the Relay changes hands or the team loses sight of the mast.
#pragma once

#include "base/base.h"
#include "client/game/objectives.h"
#include "sim/content/data.h"

namespace cl::client {

class RelayContest {
 private:
  base::Null<double> last = base::none;
  bool called = false;

 public:
  /** True in the update in which the call is due. */
  bool update(base::Null<base::Ref<RelayState>> relay, sim::TeamName team);
};

}  // namespace cl::client
