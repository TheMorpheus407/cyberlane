// What the client knows about a Program: its definition compiled with the core's own validator (so it reads the
// same normalised tree the server runs), plus what casting and drawing need from it: what a cast must name, the
// cast range, the shape a preview shows, the damage type that picks the hologram pattern, and the runtime cost.
// Pure (no DOM, no three.js), so that tests run it in Node.
#pragma once

#include <string>

#include "base/base.h"
#include "sim/content/data.h"
#include "sim/programs/types.h"

namespace cl::client {

CL_ENUM(DamageLook, kinetic, tech, override, none);

CL_ENUM(CastShapeTag, line, cone, circle, nova, target, move, self);

/** A travelling or instant line from the caster towards the cursor. */
struct CastShapeLine {
  CastShapeTag kind = CastShapeTag::line;
  double length;
  double width;
};
CL_FIELDS(CastShapeLine, kind, length, width);
CL_TAG(CastShapeLine, kind);

/** A sector from the caster towards the cursor. */
struct CastShapeCone {
  CastShapeTag kind = CastShapeTag::cone;
  double range;
  double angle;
};
CL_FIELDS(CastShapeCone, kind, range, angle);
CL_TAG(CastShapeCone, kind);

/** A circle placed at the cursor, pulled in to `range`; `delay` > 0 makes it a telegraph. */
struct CastShapeCircle {
  CastShapeTag kind = CastShapeTag::circle;
  double range;
  double radius;
  double delay;
};
CL_FIELDS(CastShapeCircle, kind, range, radius, delay);
CL_TAG(CastShapeCircle, kind);

/** An area around the caster. */
struct CastShapeNova {
  CastShapeTag kind = CastShapeTag::nova;
  double radius;
};
CL_FIELDS(CastShapeNova, kind, radius);
CL_TAG(CastShapeNova, kind);

CL_ENUM(CastShapeTargetSide, enemy, ally);

/** A unit within `range` (centre to edge). */
struct CastShapeTarget {
  CastShapeTag kind = CastShapeTag::target;
  double range;
  CastShapeTargetSide side;
};
CL_FIELDS(CastShapeTarget, kind, range, side);
CL_TAG(CastShapeTarget, kind);

/** Movement towards the cursor over `distance` (dash, leap, blink). */
struct CastShapeMove {
  CastShapeTag kind = CastShapeTag::move;
  double distance;
  bool blink;
};
CL_FIELDS(CastShapeMove, kind, distance, blink);
CL_TAG(CastShapeMove, kind);

/** Nothing to aim: effects on the caster, global effects, recalls. */
struct CastShapeSelf {
  CastShapeTag kind = CastShapeTag::self;
};
CL_FIELDS(CastShapeSelf, kind);
CL_TAG(CastShapeSelf, kind);

/** The geometry a cast shows while aiming, in metres, relative to the caster and the cursor. */
using CastShape = base::Union<CastShapeLine, CastShapeCone, CastShapeCircle, CastShapeNova, CastShapeTarget, CastShapeMove, CastShapeSelf>;

CL_ENUM(StageInfoAim, none, enemy, ally, point);

/** What one cast of a Program needs and shows: the first cast, or a further stage of a recast. */
struct StageInfo {
  StageInfoAim aim;
  double castRange;
  CastShape shape;
};
CL_FIELDS(StageInfo, aim, castRange, shape);

CL_ENUM(ProgramInfoAim, none, enemy, ally, point);

struct ProgramInfoCost {
  double integrity;
  double bandwidth;
  double energy;
  double credits;
};
CL_FIELDS(ProgramInfoCost, integrity, bandwidth, energy, credits);

struct ProgramInfo {
  base::Ref<sim::ProgramDef> def;
  base::Ref<sim::CompiledProgram> prog;
  std::string id;
  std::string name;
  sim::ProgramKind kind;
  ProgramInfoAim aim;
  /** Cast range against a unit (targeted casts), else 0. */
  double castRange;
  CastShape shape;
  /** Index 0 is the first cast (aim, castRange and shape above); further entries are the recast stages. */
  base::Array<base::Ref<StageInfo>> stages;
  /** Seconds a further stage stays castable after a cast (0 without a recast). */
  double recastWindow;
  DamageLook look;
  base::Ref<ProgramInfoCost> cost;
  double castSeconds;
  double maxCharges;
  /** Takes its owner home (mob.teleport to the base): the Uplink key casts it where the build buys the Uplink. */
  bool recall;
};
CL_FIELDS(ProgramInfo, def, prog, id, name, kind, aim, castRange, shape, stages, recastWindow, look, cost, castSeconds, maxCharges, recall);

/**
 * The Uplink every Operative holds without buying it (balance round 2: `innateUplink` in the balance of the match),
 * or null where the switch is off, the block is missing or its definition has no id. It is in nobody's build; its
 * state (charges, fill) is in the own view's `self.programs` under its id.
 */
base::Null<base::Json> innateUplinkDef(base::Ref<sim::BalanceData> balance);

/** Compiles definitions once and keeps what the client derives from them. */
class ProgramBook {
 private:
  const base::Ref<sim::ProgramSettings> settings;
  const base::Map<std::string, base::Null<base::Ref<ProgramInfo>>> cache;

 public:
  /** The innate Uplink of this match's balance (null where the switch is off), compiled like any Program. */
  const base::Null<base::Ref<ProgramInfo>> uplink;

  explicit ProgramBook(base::Ref<sim::BalanceData> balance);

  /**
   * The Program a player holds under `id`: one of its build (`build`, the public definitions), else the innate
   * Uplink, which every player holds and nobody's build lists. Null if neither has the id.
   */
  base::Null<base::Ref<ProgramInfo>> held(base::Opt<base::Array<base::Ref<sim::ProgramDef>>> build, base::Null<std::string> id);

  /** The info of a definition, or null if the core's validator refuses it. */
  base::Null<base::Ref<ProgramInfo>> info(base::Json def);

  /** Checks a definition: the core's messages, empty if it is valid. */
  base::Array<std::string> errors(base::Json def);
};

}  // namespace cl::client
