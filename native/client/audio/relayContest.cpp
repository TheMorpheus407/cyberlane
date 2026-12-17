// When MERIDIAN says "Your Relay is contested" (pure). The view names a capturing team both while its progress
// rises and while it runs back to zero with nobody at the mast, and the call came on that, too: it was heard
// while the progress bar sank back to 0 without a capture.
// So the call belongs to the moment an enemy's progress on the own Relay starts to rise, once per attempt; an
// attempt ends when the progress is gone, the Relay changes hands or the team loses sight of the mast.
#include "client/audio/relayContest.h"

namespace cl::client {

/** True in the update in which the call is due. */
bool RelayContest::update(base::Null<base::Ref<RelayState>> relay, sim::TeamName team) {
  const base::Null<double> enemy = relay != base::none && (*relay)->owner == team && (*relay)->capturing != base::none && (*relay)->capturing != team
                                       ? (*relay)->progress
                                       : base::none;
  if (enemy == base::none || *enemy <= 0) {
    last = base::none;
    called = false;
    return false;
  }
  const bool rising = last != base::none && *enemy > *last;
  last = enemy;
  if (!rising || called) return false;
  called = true;
  return true;
}

}  // namespace cl::client
