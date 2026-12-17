// Travelling skillshots and homing projectiles; what stops them is in interception.ts.
#pragma once

#include "base/base.h"
#include "sim/programs/runtimeTypes.h"
#include "sim/programs/types.h"
#include "sim/types.h"

namespace cl::sim {

/** Per-seat live projectile cap preventing unbounded entity-count DoS. */
inline constexpr double MAX_PROJECTILES_PER_SEAT = 32;

struct ShotOptions {
  /** Metres per second. */
  double speed;
  double range;
  double width;
  /** Units it may hit before it stops; 1 for a shot that stops at the first unit. */
  double maxHits;
  /** Multiplier applied to `mul` after every unit hit. */
  double falloff;
  /** Comes back to the owner after its range (hit.return), hitting up to `backHits` units at `backMul`. */
  bool returns;
  double backHits;
  double backMul;
  /** hit.bounce: extra targets the shot ricochets to and search radius. */
  base::Opt<double> bounces = base::none;
  base::Opt<double> bounceRange = base::none;
  /** hit.stick: delay in seconds before firing del.line's onEnd at the stuck unit's live position. */
  base::Opt<double> stickDelay = base::none;
  base::Opt<double> stickNode = base::none;
  /** mob.grapple: pulls the caster to the hit unit or wall. */
  base::Opt<bool> grapple = base::none;
  base::Opt<bool> grappleTerrain = base::none;
  base::Opt<double> grapplePullSpeed = base::none;
};
CL_FIELDS(ShotOptions, speed, range, width, maxHits, falloff, returns, backHits, backMul, bounces, bounceRange, stickDelay, stickNode, grapple,
          grappleTerrain, grapplePullSpeed);

/** Launches a travelling shot from the context's place along its direction. */
base::Ref<Entity> spawnShot(base::Ref<Rt> rt, base::Ref<Exec> x, base::Ref<CNode> n, base::Ref<FxCtx> c, base::Ref<ShotOptions> o);

/** Launches a shot that follows a unit and cannot be walked out of (spec v3 section 7, homing). */
base::Ref<Entity> spawnHoming(base::Ref<Rt> rt, base::Ref<Exec> x, base::Ref<CNode> n, base::Ref<FxCtx> c, base::Ref<Entity> target, double speed);

/** Moves every Program shot by one tick. Runs right after the basic-attack projectiles. */
void movePrograms(base::Ref<Rt> rt);

}  // namespace cl::sim
