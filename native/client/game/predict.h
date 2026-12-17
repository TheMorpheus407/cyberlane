// Prediction of the own Operative. A command moves the predicted body at once; the server applies the same
// command at the next window boundary. So the server's body follows the predicted one with a lead of
// (tick the command takes effect - tick it was issued), which the acknowledgement tells exactly. Each view is
// compared with the predicted position one lead earlier; a real difference (a push, a refused command, a
// different route) is applied to the prediction at once and faded out on screen within about 100 ms.
#pragma once

#include "base/base.h"
#include "client/game/nav.h"
#include "client/game/point.h"
#include "sim/view/types.h"

namespace cl::client {

CL_ENUM(PendingCommandKind, move, attack, stop);

struct PendingCommand {
  double n;
  PendingCommandKind kind;
  /** Estimated server tick when it was issued (fractional). */
  double issued;
  /** Tick at which the server applies it, once acknowledged. */
  base::Null<double> applies;
  /** Sequence number in the core, for matching `rejected` events. */
  base::Null<double> seq;
};
CL_FIELDS(PendingCommand, n, kind, issued, applies, seq);

struct Sample {
  double t;
  double x;
  double y;
};
CL_FIELDS(Sample, t, x, y);

struct AttackPrediction;
class AttackFlights;

struct TargetInfo {
  double x;
  double y;
  double radius;
  double drift = 0;
  bool chase = false;
};
CL_FIELDS(TargetInfo, x, y, radius, drift, chase);

CL_ENUM(PredictorMode, idle, move, attack);

struct PredictorStats {
  double corrections;
  double largest;
  double total;
};
CL_FIELDS(PredictorStats, corrections, largest, total);

class Predictor {
 public:
  double x = 0;
  double y = 0;
  PredictorMode mode = PredictorMode::idle;
  base::Null<double> target = base::none;
  bool alive = false;
  /** Metres per tick, from the latest view. */
  double speed = 5.0 / 30;
  double range = 6;
  double radius = 0.5;
  double facingX = 1;
  double facingY = 0;
  bool moving = false;
  /** Estimated tick until which the Operative stands for its own wind-up or channel (the core holds it, movement.ts). */
  double holdUntil = -base::Infinity;
  /** Target of the own attack that has started (AttackFlights.swing): the Operative stands for it instead of following. */
  base::Null<double> swing = base::none;
  const base::Ref<PredictorStats> stats = base::make<PredictorStats>({.corrections = 0, .largest = 0, .total = 0});

 private:
  base::Array<double> path = {};
  double idx = 0;
  double chaseAt = 0;
  double chaseX = -1e9;
  double chaseY = -1e9;
  base::Opt<Point> chaseOrigin = base::none;
  double viewTick = 0;
  double viewX = 0;
  double viewY = 0;
  base::Null<double> movingTowards = base::none;
  double offX = 0;
  double offY = 0;
  base::Null<double> lastTick = base::none;
  base::Array<base::Ref<Sample>> history = {};
  base::Array<base::Ref<PendingCommand>> commands = {};
  const base::Ref<Nav> nav;

 public:
  explicit Predictor(base::Ref<Nav> nav);

  double visualX();

  double visualY();

  base::Ref<TargetInfo> targetInfo(base::Ref<sim::EntityView> e, base::Ref<sim::PlayerView> view, double now, double tickRate,
                                   base::Ref<AttackFlights> flights) const;

  base::Ref<AttackPrediction> attackPrediction();

  /** The remaining route, for drawing the path line. */
  base::Array<double> route();

 private:
  void record(double n, PendingCommandKind kind, double now);

 public:
  /** Returns false if the server will refuse the move (no route), in which case nothing moves. */
  bool issueMove(double n, double gx, double gy, double now);

  void issueAttack(double n, double target, double now);

  /** Turns the drawn Operative towards a point (a cast aims there). */
  void face(double x, double y);

  /** Follows an attack the server's Operative took by itself (attack-move): no command of its own. */
  void adoptAttack(double target);

  /** Walks on to a point the server's Operative walks to by itself (an attack-move after its target fell). */
  void adoptMove(double gx, double gy);

  /**
   * An own gap closer (dash, leap, blink): the core ends every order given before the cast with it (sim
   * programs/move.ts), so the prediction stops chasing and walking in the same frame; the figure stands where the
   * gap closer ends until the player orders something.
   */
  void endOrder();

  void issueStop(double n, double now);

 private:
  /**
   * The server put the Operative somewhere else (Uplink, a blink): the route planned from the old place leads
   * back there, and walking it would pull the drawn figure away from the server's until the next view.
   * An order the server ended with the jump ends here too; one that goes on is planned again from here.
   */
  void replanAfterJump(bool orderEnded);

  void halt();

 public:
  void ack(double n, double applies, double seq);

  /** Command `from` is sent again (or for the first time) as `to`: it waits for its acknowledgement again. */
  void renumber(double from, double to);

  /** The server refused command `n` before the core saw it: it never takes effect. */
  void refused(double n);

  /** The core refused the command with sequence number `seq` when applying it. */
  void rejected(double seq);

  /** Advances the prediction to estimated server tick `now`. */
  void update(double now, double frameMs, base::Fn<base::Null<base::Ref<TargetInfo>>(double handle)> lookup);

 private:
  Point chasePosition(double now) const;

  bool movedSince(base::Ref<TargetInfo> t);

  void follow(double budgetIn);

  base::Null<base::Ref<Sample>> historyAt(double t);

 public:
  /** Reconciles with the server's view of the own Operative. */
  void onView(base::Ref<sim::PlayerView> view);
};

}  // namespace cl::client
