// "Your Relay is contested" (src/audio/relayContest.ts): called when an enemy's progress on the own Relay starts to
// rise, once per attempt, and never while the bar runs back to zero without a capture.
#include "client/audio/relayContest.h"
#include "base/test.h"
#include "client/game/objectives.h"
#include "sim/content/data.h"

namespace cl::client {

namespace {
using Side = sim::TeamName;
}

static base::Ref<RelayState> relay(base::Null<Side> owner, base::Null<Side> capturing, base::Null<double> progress);
static base::Array<bool> calls(base::Array<base::Ref<RelayState>> views);

static base::Ref<RelayState> relay(base::Null<Side> owner, base::Null<Side> capturing, base::Null<double> progress) {
  return base::make<RelayState>({.id = "",
                                 .x = 0,
                                 .y = 0,
                                 .entityId = 0,
                                 .visible = false,
                                 .up = false,
                                 .opensAt = base::none,
                                 .owner = owner,
                                 .lockedUntil = base::none,
                                 .captureRadius = 0,
                                 .capturing = capturing,
                                 .progress = progress});
}

static base::Array<bool> calls(base::Array<base::Ref<RelayState>> views) {
  const auto contest = base::create<RelayContest>();
  return views.map([&](base::Ref<RelayState> r) { return contest->update(r, Side::A); });
}

CL_TEST("an enemy begins to take the own Relay: one call, as its progress starts to rise") {
  test::deepEqual(calls({relay(Side::A, base::none, 0), relay(Side::A, Side::B, 0.05), relay(Side::A, Side::B, 0.1), relay(Side::A, Side::B, 0.2),
                         relay(Side::A, Side::B, 0.3)}),
                  base::Array<bool>{false, false, true, false, false});
}

CL_TEST("the progress falls back to zero without a capture: no call") {
  // The bar is first seen already running back (the team comes into sight of the mast) and sinks to zero.
  test::deepEqual(calls({relay(Side::A, Side::B, 0.6), relay(Side::A, Side::B, 0.5), relay(Side::A, Side::B, 0.3), relay(Side::A, Side::B, 0.1),
                         relay(Side::A, base::none, 0)}),
                  base::Array<bool>{false, false, false, false, false});
}

CL_TEST("one call per attempt: a new attempt after the bar was back at zero is called again") {
  test::deepEqual(calls({relay(Side::A, Side::B, 0.1), relay(Side::A, Side::B, 0.2), relay(Side::A, Side::B, 0.1), relay(Side::A, Side::B, 0.2),
                         relay(Side::A, base::none, 0), relay(Side::A, Side::B, 0.1), relay(Side::A, Side::B, 0.2)}),
                  base::Array<bool>{false, true, false, false, false, false, true});
}

CL_TEST("the own team's capture and a Relay nobody holds are not the own Relay contested") {
  test::deepEqual(
      calls({relay(Side::B, Side::A, 0.1), relay(Side::B, Side::A, 0.2), relay(base::none, Side::B, 0.1), relay(base::none, Side::B, 0.2)}),
      base::Array<bool>{false, false, false, false});
}

}  // namespace cl::client
