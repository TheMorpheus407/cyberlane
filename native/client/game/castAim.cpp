// Quick cast at the cursor: from a Program, the caster, the cursor and the unit under it, what the preview shows
// and which command a release sends. Pure, so that it runs the same in the frame loop and in tests. The checks
// mirror the core's cast checks (runtime.ts castProgram) where the client can know them; the server decides.
#include "client/game/castAim.h"

namespace cl::client {

namespace {
struct UnitDirResult;
}

static base::Ref<UnitDirResult> unitDir(double sx, double sy, double x, double y, double fallbackX);

base::Record<std::string> CAST_REASON_TEXT() {
  static thread_local const base::Record<std::string> value = {
      {"noCharge", "No charge"},
      {"noBandwidth", "Not enough Bandwidth"},
      {"noEnergy", "Not enough Energy"},
      {"noIntegrity", "Not enough Integrity"},
      {"noCredits", "Not enough Credits"},
      {"silenced", "Silenced"},
      {"disabled", "Stunned"},
      {"rooted", "Rooted"},
      {"busy", "Already casting"},
      {"needsTarget", "No target under the cursor"},
      {"outOfRange", "Out of range"},
      {"wrongSide", "Wrong target"},
      {"wrongClass", "Cannot target that"},
      {"notVisible", "Target not visible"},
      {"invalidTarget", "Invalid target"},
      {"invulnerable", "Target is invulnerable"},
      {"notSelf", "Cannot target yourself"},
      {"passive", "Passive: always on"},
      {"unknownProgram", "Program not owned"},
      {"dead", "Offline"},
      {"needsPoint", "Needs a point"},
  };
  return value;
}

namespace {

struct UnitDirResult {
  double dx;
  double dy;
  double d;
};
CL_FIELDS(UnitDirResult, dx, dy, d);

}  // namespace

static base::Ref<UnitDirResult> unitDir(double sx, double sy, double x, double y, double fallbackX) {
  const double dx = x - sx;
  const double dy = y - sy;
  const double d = base::sqrt(dx * dx + dy * dy);
  return d > 1e-4 ? base::make<UnitDirResult>({.dx = dx / d, .dy = dy / d, .d = d}) : base::make<UnitDirResult>({.dx = fallbackX, .dy = 0, .d = 0});
}

/** The aim, range and shape of the cast `i` describes: the first cast or the pending recast stage. */
base::Ref<StageInfo> stageOf(base::Ref<AimInput> i) {
  const auto stages = i->info->stages;
  return stages[base::max(0, base::min(i->stage.orElse(0), stages.length() - 1))];
}

/** Readiness the client can check before sending: charge, resources, control, an ongoing cast. */
base::Null<std::string> readiness(base::Ref<AimInput> i) {
  const auto info = i->info;
  if (info->kind == sim::ProgramKind::passive) return "passive";
  if (i->busy) return "busy";
  if (i->disabled) return "disabled";
  // A further stage of a recast is free: no charge, no cost (runtime.ts castProgram).
  const bool first = (i->stage.orElse(0)) == 0;
  if (first && info->maxCharges > 0 && i->charges < 1) return "noCharge";
  if (first && i->bandwidth < info->cost->bandwidth) return "noBandwidth";
  if (first && i->energy < info->cost->energy) return "noEnergy";
  if (first && info->cost->integrity > 0 && i->integrity <= info->cost->integrity) return "noIntegrity";
  if (first && info->cost->credits > 0 && i->credits < info->cost->credits) return "noCredits";
  const auto st = stageOf(i);
  if (i->rooted) {
    if (const auto shapeMove = st->shape.tryAs<CastShapeMove>(); shapeMove && !shapeMove->blink) return "rooted";
  }
  return base::none;
}

base::Ref<AimResult> aimCast(base::Ref<AimInput> i) {
  const auto info = i->info;
  const auto st = stageOf(i);
  const auto shape = st->shape;
  const auto aimDef = info->prog->aims.get(base::min(i->stage.orElse(0), info->prog->aims.length() - 1));
  const double facing = i->myTeam == "A" ? 1 : -1;
  const auto dir = unitDir(i->sx, i->sy, i->cx, i->cy, facing);
  const base::Array<base::Ref<AimResultShapes>> shapes{};
  base::Null<std::string> reason = readiness(i);
  base::Null<base::Ref<AimUnit>> target = base::none;
  const auto cmd = base::make<sim::CommandCast>({.type = sim::CommandTag::cast, .program = info->id});

  if (st->aim == StageInfoAim::enemy || st->aim == StageInfoAim::ally) {
    const double range = st->castRange;
    shapes.push(base::make<AimResultShapes>({.shape = base::make<HoloShapeRange>({.x = i->sx, .y = i->sy, .radius = range}), .main = false}));
    const auto h = i->hovered;
    const auto classes = (*aimDef)->classes;
    if (st->aim == StageInfoAim::enemy) {
      if (h && h->team != i->myTeam && classes.includes(h->kind)) target = h;
    } else if (h && h->team == i->myTeam && classes.includes(h->kind)) {
      target = h;
    }
    if (target && target->id == i->selfId && !(*aimDef)->includeSelf) target = base::none;
    if (!target && st->aim == StageInfoAim::ally && (*aimDef)->includeSelf) {
      target = base::make<AimUnit>({.id = i->selfId, .x = i->sx, .y = i->sy, .radius = i->selfRadius, .team = i->myTeam, .kind = "operative"});
    }
    if (!target) {
      if (!reason.has()) reason = "needsTarget";
    } else {
      const double dx = target->x - i->sx;
      const double dy = target->y - i->sy;
      const double reach = range + target->radius;
      if (target->id != i->selfId && dx * dx + dy * dy > reach * reach) {
        if (!reason.has()) reason = "outOfRange";
      }
      shapes.push(base::make<AimResultShapes>(
          {.shape = base::make<HoloShapeTarget>({.x = target->x, .y = target->y, .radius = target->radius}), .main = true}));
      if (target->id != i->selfId) cmd->target = target->id;
    }
    // A targeted cast also carries the cursor as its aim point (direction of dashes below it).
    cmd->x = i->cx;
    cmd->y = i->cy;
    return base::make<AimResult>({.cmd = reason == base::none ? base::Null<base::Ref<sim::CommandCast>>(cmd) : base::none,
                                  .reason = reason,
                                  .shapes = shapes,
                                  .target = target});
  }

  cmd->x = i->cx;
  cmd->y = i->cy;
  switch (CL_GET(shape, kind)) {
    case CastShapeTag::line: {
      const auto shapeLine = shape.as<CastShapeLine>();
      shapes.push(base::make<AimResultShapes>(
          {.shape = base::make<HoloShapeLine>(
               {.x = i->sx, .y = i->sy, .dx = dir->dx, .dy = dir->dy, .length = shapeLine->length, .width = shapeLine->width}),
           .main = true}));
      break;
    }
    case CastShapeTag::cone: {
      const auto shapeCone = shape.as<CastShapeCone>();
      shapes.push(base::make<AimResultShapes>(
          {.shape = base::make<HoloShapeCone>(
               {.x = i->sx, .y = i->sy, .dx = dir->dx, .dy = dir->dy, .range = shapeCone->range, .angle = shapeCone->angle}),
           .main = true}));
      break;
    }
    case CastShapeTag::circle: {
      const auto shapeCircle = shape.as<CastShapeCircle>();
      const double d = base::min(dir->d, shapeCircle->range);
      shapes.push(
          base::make<AimResultShapes>({.shape = base::make<HoloShapeRange>({.x = i->sx, .y = i->sy, .radius = shapeCircle->range}), .main = false}));
      shapes.push(base::make<AimResultShapes>(
          {.shape = base::make<HoloShapeCircle>({.x = i->sx + dir->dx * d, .y = i->sy + dir->dy * d, .radius = shapeCircle->radius}), .main = true}));
      break;
    }
    case CastShapeTag::nova: {
      const auto shapeNova = shape.as<CastShapeNova>();
      shapes.push(
          base::make<AimResultShapes>({.shape = base::make<HoloShapeCircle>({.x = i->sx, .y = i->sy, .radius = shapeNova->radius}), .main = true}));
      break;
    }
    case CastShapeTag::move: {
      const auto shapeMove = shape.as<CastShapeMove>();
      if (shapeMove->blink) {
        const double d = base::min(dir->d, shapeMove->distance);
        shapes.push(base::make<AimResultShapes>(
            {.shape = base::make<HoloShapeRange>({.x = i->sx, .y = i->sy, .radius = shapeMove->distance}), .main = false}));
        shapes.push(base::make<AimResultShapes>(
            {.shape = base::make<HoloShapeCircle>({.x = i->sx + dir->dx * d, .y = i->sy + dir->dy * d, .radius = i->selfRadius + 0.2}),
             .main = true}));
      } else {
        shapes.push(base::make<AimResultShapes>(
            {.shape = base::make<HoloShapeLine>(
                 {.x = i->sx, .y = i->sy, .dx = dir->dx, .dy = dir->dy, .length = shapeMove->distance, .width = i->selfRadius * 2}),
             .main = true}));
      }
      break;
    }
    case CastShapeTag::target:
    case CastShapeTag::self:
      shapes.push(base::make<AimResultShapes>(
          {.shape = base::make<HoloShapeRing>({.x = i->sx, .y = i->sy, .inner = i->selfRadius + 0.15, .outer = i->selfRadius + 0.5}), .main = true}));
      break;
  }
  return base::make<AimResult>({.cmd = reason == base::none ? base::Null<base::Ref<sim::CommandCast>>(cmd) : base::none,
                                .reason = reason,
                                .shapes = shapes,
                                .target = target});
}

}  // namespace cl::client
