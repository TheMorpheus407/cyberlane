// Adaptive match music state machine: safe-base sanctuary -> calm lane groove -> objective tension -> Core climax (pure).
#pragma once

#include "base/base.h"

namespace cl::client {

CL_ENUM(MatchMusicIntensity, base_, calm, objective, core);

struct MusicSignals {
  /** Any Core is currently vulnerable/exposed or own Core took damage recently. */
  bool coreExposed;
  /** Relay is being actively captured/contested, Wrecker is up or being fought, or a Wrecker mech is marching. */
  bool objectiveActive;
  /** High-density operative teamfight happening near the camera (3+ operatives trading damage). */
  bool heavyFight;
  /** Local player is alive inside safe home base (own Core unexposed): immediately yields to calm base bed. */
  base::Opt<bool> inSafeBase = base::none;
  /** Local player is dead: immediately pulls back combat percussion instead of pounding through death screen. */
  base::Opt<bool> dead = base::none;
};
CL_FIELDS(MusicSignals, coreExposed, objectiveActive, heavyFight, inSafeBase, dead);

/** Match loop bar length (dark cyberpunk score is strictly 120.00 BPM -> 2.000 s per bar). */
inline constexpr double MATCH_BAR_SECONDS = 2.0;
/** Hold elevated states for 10 s after the trigger ends so music never ping-pongs. */
inline constexpr double EXIT_HOLD_SECONDS = 10.0;

struct MusicDirectorHistory {
  MatchMusicIntensity state;
  double at;
};
CL_FIELDS(MusicDirectorHistory, state, at);

class MusicDirector {
 private:
  MatchMusicIntensity current = MatchMusicIntensity::calm;
  double lastCoreAt = -1e9;
  double lastObjectiveAt = -1e9;

 public:
  const base::Array<base::Ref<MusicDirectorHistory>> history = {};

  MatchMusicIntensity state();
  void reset();

  /** Immediately switches to the calm safe-base bed and clears lane combat hold timers (e.g. on respawn or safe Uplink). */
  void resetToBase(base::Opt<double> now = base::none);

  /** Evaluates the desired match intensity at time `now` (seconds); returns new state if changed, else null. */
  base::Null<MatchMusicIntensity> update(double now, base::Ref<MusicSignals> sig);
};

/** Next bar boundary at or slightly after `now` given the synchronized stem start time `origin`. */
double nextBarTime(double now, double origin, double barSec = MATCH_BAR_SECONDS);

}  // namespace cl::client
