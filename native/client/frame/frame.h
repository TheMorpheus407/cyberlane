// The seam's Frame filled from a stepped match: the reference of native/client/frame/ (frame, entities, self).
// The fields and their names are those of native/client/view/*.h; an enum is written as its enumerator's name, a
// `float` field is rounded to single precision here as the C++ assignment does, times are seconds on the display
// clock (ticks / tick rate). What the browser client decided inside its drawing code (units.ts, bars.ts,
// actionbar.ts, effects.ts) and the seam wants decided by the logic is decided here; each such rule says where its
// numbers come from.
//
// Parts the first cut leaves empty are listed in port/design/port-client.md with the file that fills each
// (frame/hud, frame/shop, frame/editor, frame/screens, frame/audio, frame/bars for the bars' sizes).
#pragma once

#include <string>

#include "base/base.h"
#include "client/game/drawnSpeed.h"
#include "client/game/uplinkState.h"
#include "client/match/match.h"
#include "protocol/messages.h"
#include "sim/systems/events.h"
#include "sim/view/types.h"

namespace cl::client {

using Json = base::Record<base::Json>;

struct Track {
  double x;
  double y;
  double facingX;
  double facingY;
  base::Ref<SpeedTrack> speed;
  double integrity;
  double loss;
  double lossHeldUntil;
  Json action;
  double serial;
  double concealed;
  /** The last attack's place in its chain and whether it was a strike; the chains of strikes and of shots are counted apart (figureAnim.ts comboCursor). */
  double combo;
  bool melee;
  double comboMelee;
  double comboRanged;
  double lastMeleeAt;
  double lastRangedAt;
  /** An attack that waits for the cast before it to be through (figureAnim.ts prepAttack), and until when a cast holds. */
  base::Null<Json> pending;
  double castUntil;
  double seen;
};
CL_FIELDS(Track, x, y, facingX, facingY, speed, integrity, loss, lossHeldUntil, action, serial, concealed, combo, melee, comboMelee, comboRanged,
          lastMeleeAt, lastRangedAt, pending, castUntil, seen);

/** An Operative's Uplink in this frame (uplinkState.ts ActiveUplinkChannel) with what the Action needs besides. */
struct UplinkNow {
  double startedAt;
  double remaining;
  double progress;
  double anticipation;
  std::string program;
  bool predicted;
  bool fresh;
};
CL_FIELDS(UplinkNow, startedAt, remaining, progress, anticipation, program, predicted, fresh);

/** The Program an Uplink channels, and whether it is the own prediction (FrameBuilder::uplinks). */
struct UplinkProgram {
  std::string program;
  bool predicted;
};
CL_FIELDS(UplinkProgram, program, predicted);

/** A unit that died: where it was listed last, and from when to when its body lies there. */
struct Fallen {
  double startedAt;
  double endsAt;
  base::Null<Json> body;
};
CL_FIELDS(Fallen, startedAt, endsAt, body);

class BeatH {
 public:
  virtual ~BeatH() = default;
  virtual void startAction(double id, Json a) = 0;
  virtual void face(double id, double x, double y) = 0;
  virtual double combo(double id, double when, bool melee) = 0;
  virtual double at(base::Null<double> tick) = 0;
};

class FrameBuilder {
 private:
  const base::Ref<protocol::MatchStart> match;
  /** A pickup's whole time on the ground in ticks (objectives.ts pickupOf). */
  const double pickupTicks;
  /** The tick from which the Relay can be taken (objectives.ts objectiveRules), if the balance gives one. */
  const base::Opt<double> relayFirstTick;
  const base::Map<double, base::Ref<Track>> tracks{};
  const base::Map<double, base::Ref<Fallen>> fallen{};
  /** The entities of the frame before, by id: what a body that falls in this frame looked like. */
  base::Map<double, Json> listed{};
  double frameNo = 0;
  double fogRevision = 0;
  double fogSum = -1;
  /** The Uplinks of all visible Operatives (uplinkState.ts), those of this frame by unit, and when each began. */
  const base::Ref<UplinkTracker> uplinkTracker = base::create<UplinkTracker>();

 public:
  /** What the tracker said in the frame built last: the sound of an Uplink follows it (session.ts, audio.syncUplink). */
  base::Array<base::Ref<UplinkTransition>> uplinkTransitions{};
  /** The channels the tracker holds (uplinkState.ts), active or not. */
  base::Array<base::Ref<ActiveUplinkChannel>> uplinkChannels();

 private:
  base::Map<double, base::Ref<UplinkNow>> uplinkNow{};
  const base::Map<double, double> uplinkSince{};
  /** The own Uplink cast that has taken the Operative home: it does not start a second channel while its grace runs. */
  base::Null<double> uplinkDeparted = base::none;
  /** The server tick at which the own Uplink ended; older snapshots must not revive a cut channel (game.ts ownUplinkCutTick). */
  double uplinkCutTick = -base::Infinity;

 public:
  explicit FrameBuilder(base::Ref<protocol::MatchStart> match);

 private:
  std::string relation(sim::ViewTeam team, double id, double selfId);
  std::string teamName(sim::ViewTeam team);
  /** A death was told: the body is kept from the frame before, or from the frames in which the view still lists it. */
  void fall(double id, double when, bool operative);
  base::Ref<Track> track(double id, double x, double y, double integrity);

 public:
  /** One frame of a match. `seconds`: real time since the frame before; `rttMs`: the connection's round trip. */
  Json build(base::Ref<Match> m, base::Ref<MatchFrame> fr, double seconds, double rttMs, bool connected);

 private:
  /**
   * The Uplinks of this frame (game.ts syncUplinks, uplinkState.ts): every visible Operative that channels a Program
   * that takes its owner home is sampled, the own one from the prediction and the others from the view at render
   * time, and the tracker says which channels run and what began, broke, left and arrived.
   */
  void uplinks(base::Ref<Match> m, base::Ref<MatchFrame> fr, double now, base::Array<Json> events);

  /**
   * What a body is doing (entities.h, Action). The own Operative's comes from the prediction (the cast it began,
   * the attack that has started), everybody else's from the view at render time: `casting` is a wind-up or a
   * channel with its end, a stun or a knock-up holds the body, a body that moved is moving. An attack is started by
   * its beat (beat()) and lasts until the hit or the projectile's launch; it then falls back to this.
   */
  Json action(base::Ref<Match> m, base::Ref<MatchFrame> fr, base::Ref<sim::EntityView> e, base::Ref<Track> t, bool own, double speed, double now);
  Json self(base::Ref<Match> m, base::Ref<MatchFrame> fr, double now, base::Fn<double(base::Null<double>)> at);

  /** One beat in the seam's shape (events.h). */
  void beat(base::Ref<Match> m, base::Ref<MatchFrame> fr, MatchBeat b, base::Array<Json> out, base::Ref<BeatH> h);
};

using sim::ViewEvent;

using sim::PlayerView;

}  // namespace cl::client
