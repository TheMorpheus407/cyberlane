#pragma once

#include <string>

#include "base/base.h"
#include "client/game/point.h"
#include "sim/view/types.h"

namespace cl::client {

/**
 * A target as it is drawn (`x`, `y`: the interpolated place, a moment in the past). `serverX`, `serverY` and `drift`
 * say where the core has it: its place in the newest view and how far it can have walked since then.
 */
struct Target : Point {
  double radius;
  base::Opt<double> height = base::none;
  base::Opt<double> serverX = base::none;
  base::Opt<double> serverY = base::none;
  base::Opt<double> drift = base::none;
};
CL_FIELDS_EXTENDS(Target, Point, radius, height, serverX, serverY, drift);

/** The own Operative is drawn at `x`, `y`. Range is measured from `coreX`, `coreY`. */
struct AttackPrediction : Point {
  std::string mode;
  base::Null<double> target;
  double range;
  base::Opt<double> coreX = base::none;
  base::Opt<double> coreY = base::none;
};
CL_FIELDS_EXTENDS(AttackPrediction, Point, mode, target, range, coreX, coreY);

bool inChaseRange(double x, double y, double targetX, double targetY, double drift, double reach);

struct ShotViewSelf {
  double id;
  double attackCooldown;
  double attackReadyIn;
  bool alive;
};
CL_FIELDS(ShotViewSelf, id, attackCooldown, attackReadyIn, alive);

struct ShotViewEntities {
  double id;
  base::Null<double> sourceId;
  base::Null<double> targetId;
  sim::EntityViewKind kind;
  std::string subtype;
};
CL_FIELDS(ShotViewEntities, id, sourceId, targetId, kind, subtype);

struct ShotView {
  double tick;
  base::Ref<ShotViewSelf> self;
  base::Array<base::Ref<ShotViewEntities>> entities;
};
CL_FIELDS(ShotView, tick, self, entities);

struct Flight : Point {
  double target;
  double order;
  double firedTick;
  base::Null<double> launchTick;
  base::Null<double> hitTick;
  double estimateHit;
  double lastMs;
  base::Null<double> withdrawn;
  double dx;
  double dy;
  double travel;
  double h;
  double opacity;
  bool burning;
  base::Opt<bool> amplified = base::none;
  base::Null<double> projectile;
  base::Opt<bool> awaitingMuzzle = base::none;
  /** Suppresses drawing the ranged projectile mesh (used for VOLTY melee bonks while still covering the server shot). */
  base::Opt<bool> hideBolt = base::none;
  /** Fits remaining flight motion linearly onto `hitTick` so the tip arrives on the impact frame instead of stalling early. */
  base::Opt<bool> syncedArrival = base::none;
};
CL_FIELDS_EXTENDS(Flight, Point, target, order, firedTick, launchTick, hitTick, estimateHit, lastMs, withdrawn, dx, dy, travel, h, opacity, burning,
                  amplified, projectile, awaitingMuzzle, hideBolt, syncedArrival);

struct AttackFlightsStats {
  double fired;
  double confirmed;
  double takenBack;
};
CL_FIELDS(AttackFlightsStats, fired, confirmed, takenBack);

// The muzzle responds in the input frame. Until the launch arrives, budget time for the command
// window and interpolation. Confirmation changes the remaining flight time, never the head position.
class AttackFlights {
 public:
  const base::Array<base::Ref<Flight>> shots = {};
  const base::Ref<AttackFlightsStats> stats = base::make<AttackFlightsStats>({.fired = 0, .confirmed = 0, .takenBack = 0});
  double holdUntil = -base::Infinity;
  double lastFiredMs = 0;
  bool burning = false;
  /**
   * The target of the attack that has started in the prediction, as in the core (sim systems/swing.ts): it began
   * at most ATTACK_WINDUP_TICKS before the attack was ready with the target in range, and is released when ready
   * wherever the target has gone; the predicted Operative stands for it.
   */
  base::Null<double> swing = base::none;

 private:
  base::Opt<double> latestTick = base::none;
  double readyTick = 0;
  double cooldown = 30;
  double order = -1;
  const double speed;
  const double windowTicks;
  const double tickRate;
  // The interpolator can still show the last snapshot containing a projectile after its damage event.
  const base::Map<double, double> coveredUntil = {};

 public:
  AttackFlights(double speed, double windowTicks, double tickRate);
  double confirmationTicks() const;
  double currentOrder();
  void setOrder(double n);
  void renumber(double from, double to);
  void onView(base::Ref<ShotView> view);
  bool covers(base::Null<double> target, base::Opt<double> projectileId = base::none);
  bool confirm(base::Null<double> target, base::Opt<double> tick = base::none);
  void scheduleHit(double target, double tick);
  void refused(double order, double now);
  void takeBackAll(double now);

 private:
  /** True while the core's own shot of this flight is in the newest view: the flight lasts as long as that shot does. */
  bool inFlight(base::Ref<Flight> s);
  void withdraw(base::Ref<Flight> s, double now);

 public:
  /** Seconds until the next foreseen basic shot when locked onto a target in range, or null if not imminent. */
  base::Null<double> nextReadySeconds(double est, base::Ref<AttackPrediction> p, base::Fn<base::Null<base::Ref<Target>>(double id)> at, bool alive);
  bool update(double now, double est, base::Ref<AttackPrediction> p, base::Fn<base::Null<base::Ref<Target>>(double id)> at, bool alive,
              base::Opt<double> renderArg = base::none);
};

}  // namespace cl::client
