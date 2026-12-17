// Adaptive match music state machine: safe-base sanctuary -> calm lane groove -> objective tension -> Core climax (pure).
#include "client/audio/musicDirector.h"

namespace cl::client {

MatchMusicIntensity MusicDirector::state() {
  return current;
}

void MusicDirector::reset() {
  current = MatchMusicIntensity::calm;
  lastCoreAt = -1e9;
  lastObjectiveAt = -1e9;
  history.setLength(0);
}

/** Immediately switches to the calm safe-base bed and clears lane combat hold timers (e.g. on respawn or safe Uplink). */
void MusicDirector::resetToBase(base::Opt<double> now) {
  lastObjectiveAt = -1e9;
  if (current != MatchMusicIntensity::base_) {
    current = MatchMusicIntensity::base_;
    if (now.has()) {
      history.push(base::make<MusicDirectorHistory>({.state = MatchMusicIntensity::base_, .at = base::round(*now * 100) / 100}));
      if (history.length() > 40) history.shift();
    }
  }
}

/** Evaluates the desired match intensity at time `now` (seconds); returns new state if changed, else null. */
base::Null<MatchMusicIntensity> MusicDirector::update(double now, base::Ref<MusicSignals> sig) {
  if (sig->coreExposed) lastCoreAt = now;
  if (!sig->inSafeBase.orElse(false) && !sig->dead.orElse(false) && (sig->objectiveActive || sig->heavyFight)) {
    lastObjectiveAt = now;
  }

  MatchMusicIntensity want = MatchMusicIntensity::calm;
  if (sig->inSafeBase.orElse(false) || sig->dead.orElse(false)) {
    // Safe-base sanctuary relief and death pullback hold even while a Core is exposed; leaving base ramps straight back to core.
    lastObjectiveAt = -1e9;
    want = MatchMusicIntensity::base_;
  } else if (sig->coreExposed || now - lastCoreAt < EXIT_HOLD_SECONDS) {
    want = MatchMusicIntensity::core;
  } else if (sig->objectiveActive || sig->heavyFight || now - lastObjectiveAt < EXIT_HOLD_SECONDS) {
    want = MatchMusicIntensity::objective;
  }
  if (want == current) return base::none;
  current = want;
  history.push(base::make<MusicDirectorHistory>({.state = want, .at = base::round(now * 100) / 100}));
  if (history.length() > 40) history.shift();
  return want;
}

/** Next bar boundary at or slightly after `now` given the synchronized stem start time `origin`. */
double nextBarTime(double now, double origin, double barSec) {
  if (now <= origin) return origin;
  const double bars = base::ceil((now - origin + 0.04) / barSec);
  return origin + bars * barSec;
}

}  // namespace cl::client
