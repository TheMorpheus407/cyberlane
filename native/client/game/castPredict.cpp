// Prediction of the own casts, the pattern of the predicted basic attack (attackPredict.ts) applied to Programs.
//
// Between the release of a Program key and the server's cast drawn at render time lie the wait for the command
// window, the view after it and the render delay (170 to 260 ms in the 4v4 modes, measured). The own Operative
// already lives in the present (predict.ts), so its casts are predicted there too: at the release the wind-up
// starts at the drawn Operative, and what the core will create when the wind-up ends (travelling shots, homing
// shots, zones, telegraphs, traps, the flash of an instant area) is drawn from then on, with the core's timing
// and geometry (the Program's own tree, walls from the core's grid). The core applies the cast at the next window
// boundary; the prediction runs ahead of it by that wait, exactly like the predicted movement.
//
// Only the own presentation is predicted: no hits, no damage numbers, no statuses on anyone. A predicted shot that
// stops at the first unit waits where it would meet a unit (it fades there without an impact); if the server's
// shot is later seen beyond that unit, the predicted shot flies on. Damage keeps coming from the server.
//
// Each prediction waits for the server's cast event (two command windows and 9 ticks, as the basic attack). It
// is taken back (faded out, in the refused style) when the server or the core refuses the command, when the core
// drops it for a later action in the same window, when the cast event does not come in time, or when the wind-up
// is interrupted before anything was created. Once the server's own shot or zone is in a view, the prediction is
// moved onto it (position, direction, timing) and the server's copy is not drawn a second time.
//
// Pure: no DOM, no three.js. The game feeds it the clock (estimated server tick of the present), the views, and
// the drawn positions; it hands back hologram shapes.
#include "client/game/castPredict.h"

#include "base/inexact.h"

namespace cl::client {

static double ticksOf(double tickRate, double seconds);
static base::Array<base::Ref<sim::CNode>> kidsOf(base::Ref<sim::CompiledProgram> prog, base::Ref<sim::CNode> n, std::string slot);
static bool accepts(std::string side, base::Array<std::string> affects, std::string myTeam, base::Ref<DrawnUnit> u);

/** How long a taken-back prediction takes to fade out. */
constexpr double TAKE_BACK_MS = 220;
/** How long the flash of an instant area stays. */
constexpr double AREA_MS = 260;
/** How long a shot that reached its end, or waits at a unit, takes to fade. */
constexpr double END_FADE_MS = 90;
/** Half-life of the visual offset when a prediction is moved onto the server's object. */
constexpr double SMOOTH_HALF_LIFE_MS = 60;
/** A shot is seen past a unit it waited at by this much before it flies on. */
constexpr double PASSED_MARGIN = 0.6;

static double ticksOf(double tickRate, double seconds) {
  if (seconds <= 0) return 0;
  return base::max(1, base::round(seconds * tickRate));
}

static base::Array<base::Ref<sim::CNode>> kidsOf(base::Ref<sim::CompiledProgram> prog, base::Ref<sim::CNode> n, std::string slot) {
  return n->kids.get(slot).orElse({}).map([&](double k) { return prog->nodes[k]; });
}

/** The list a cast of `stage` runs at its release: the activation's `do` (or a channel's `onStart`), or a stage's `do`. */
base::Array<base::Ref<CastLevelResult>> castLevel(base::Ref<sim::CompiledProgram> prog, double stage) {
  const auto root = prog->nodes[0];
  if (stage > 0 && prog->recast != base::none) {
    const auto stages = prog->recast->kids.get("stages").orElse({});
    const base::Opt<double> s = stages.get(stage - 1);
    if (s != base::none) return {base::make<CastLevelResult>({.slot = "do", .node = prog->nodes[*s]})};
  }
  if (prog->kind == sim::ProgramKind::channel) return {base::make<CastLevelResult>({.slot = "onStart", .node = root})};
  return {base::make<CastLevelResult>({.slot = "do", .node = root})};
}

/** Distance along a shot's path at which the core's step-wise wall test ends it (or the range). */
double wallDistance(base::Fn<bool(double ax, double ay, double bx, double by)> lineClear, double ox, double oy, double dx, double dy, double step,
                    double range) {
  double d = 0;
  const double s = base::max(0.05, step);
  while (d < range) {
    const double next = base::min(range, d + s);
    if (!lineClear(ox + dx * d, oy + dy * d, ox + dx * next, oy + dy * next)) return d;
    d = next;
  }
  return range;
}

/**
 * The shapes of a wind-up at the caster: the aimed line, cone or circle, a target mark on a named unit, or a ring.
 * Shared with the drawing of other Operatives' wind-ups (programFx.ts).
 */
base::Array<HoloShape> windupShapes(base::Null<CastShape> shape, base::Ref<WindupShapesCaster> caster, base::Ref<WindupShapesAim> aim,
                                    base::Null<base::Ref<WindupShapesTarget>> target, bool named) {
  const double dx0 = aim->x - caster->x;
  const double dy0 = aim->y - caster->y;
  const double d0 = base::sqrt(dx0 * dx0 + dy0 * dy0);
  const double dx = d0 > 1e-3 ? dx0 / d0 : 1;
  const double dy = d0 > 1e-3 ? dy0 / d0 : 0;
  if (named)
    return target ? base::Array<HoloShape>{base::make<HoloShapeTarget>({.x = target->x, .y = target->y, .radius = target->r})}
                  : base::Array<HoloShape>{};
  if (!shape) return {base::make<HoloShapeRing>({.x = caster->x, .y = caster->y, .inner = caster->r + 0.2, .outer = caster->r + 0.5})};
  switch (CL_GET(*shape, kind)) {
    case CastShapeTag::line: {
      const auto shapeLine = shape->as<CastShapeLine>();
      return {
          base::make<HoloShapeLine>({.x = caster->x, .y = caster->y, .dx = dx, .dy = dy, .length = shapeLine->length, .width = shapeLine->width})};
    }
    case CastShapeTag::cone: {
      const auto shapeCone = shape->as<CastShapeCone>();
      return {base::make<HoloShapeCone>({.x = caster->x, .y = caster->y, .dx = dx, .dy = dy, .range = shapeCone->range, .angle = shapeCone->angle})};
    }
    case CastShapeTag::circle: {
      const auto shapeCircle = shape->as<CastShapeCircle>();
      const double d = base::min(d0, shapeCircle->range);
      return {base::make<HoloShapeCircle>({.x = caster->x + dx * d, .y = caster->y + dy * d, .radius = shapeCircle->radius})};
    }
    case CastShapeTag::nova: {
      const auto shapeNova = shape->as<CastShapeNova>();
      return {base::make<HoloShapeCircle>({.x = caster->x, .y = caster->y, .radius = shapeNova->radius})};
    }
    case CastShapeTag::move: {
      const auto shapeMove = shape->as<CastShapeMove>();
      return {base::make<HoloShapeLine>(
          {.x = caster->x, .y = caster->y, .dx = dx, .dy = dy, .length = base::min(shapeMove->distance, base::max(d0, 1)), .width = caster->r * 2})};
    }
    default:
      return {base::make<HoloShapeRing>({.x = caster->x, .y = caster->y, .inner = caster->r + 0.2, .outer = caster->r + 0.5})};
  }
}

namespace {
struct AtResult {
  double x;
  double y;
};
CL_FIELDS(AtResult, x, y);
}  // namespace

/**
 * What the core creates when a cast of `info` (stage `stage`) is released at `aim`: the pieces with their delay in
 * ticks after the release. Mirrors the resolvers of the deliveries and world objects at cast level
 * (packages/sim/src/programs/blocks/del.ts, wld.ts; objects.ts); effects, movement and anything below a hit or a
 * condition are left to the server.
 */
base::Array<base::Ref<PlanCastResult>> planCast(base::Ref<ProgramInfo> info, double stage, base::Ref<CastAimInfo> aim,
                                                base::Ref<CastPredictorOptions> opts) {
  const auto prog = info->prog;
  const double rate = opts->tickRate;
  const base::Array<base::Ref<PlanCastResult>> out;
  // The cast's direction and aim point, as castProgram sets them: the aim point clamped to the map, the direction
  // from the caster towards it (the enemy side of the map without one).
  const double ax = base::max(0, base::min(opts->width, aim->ax));
  const double ay = base::max(0, base::min(opts->height, aim->ay));
  double dx = aim->team == "A" ? 1 : -1;
  double dy = 0;
  const double vx = ax - aim->sx;
  const double vy = ay - aim->sy;
  const double vd = base::sqrt(vx * vx + vy * vy);
  if (vd > 1e-6) {
    dx = vx / vd;
    dy = vy / vd;
  }
  const auto at = [](double x, double y) {
    return base::make<AtResult>({.x = x, .y = y});
  };
  const auto pulledIn = [&](double range) {
    if (vd <= range || vd < 1e-6) return at(ax, ay);
    return at(aim->sx + dx * range, aim->sy + dy * range);
  };
  base::Fn<void(base::Ref<sim::CNode>, double, base::Ref<AtResult>, bool)> visit;
  visit = [&](base::Ref<sim::CNode> n, double delay, base::Ref<AtResult> place, bool atCast) {
    const auto p = n->p;

    if (n->block == "del.line") {
      const base::Null<base::Ref<sim::CNode>> hit =
          n->kids.get("hit").orElse({}).length() > 0 ? base::Null<base::Ref<sim::CNode>>(prog->nodes[n->kids["hit"][0]]) : base::none;
      const std::string rule = hit == base::none ? "hit.first" : hit->block;
      const double speed = (p["speed"].asNumber()) / rate;
      const double range = p["range"].asNumber();
      out.push(
          base::make<PlanCastResult>({.delay = delay,
                                      .piece = base::make<ShotPiece>({.start = 0,
                                                                      .ox = place->x,
                                                                      .oy = place->y,
                                                                      .dx = dx,
                                                                      .dy = dy,
                                                                      .speed = speed,
                                                                      .range = range,
                                                                      .width = p["width"].asNumber(),
                                                                      .stopsAtUnit = rule == "hit.first",
                                                                      .returns = rule == "hit.return",
                                                                      .side = p["side"].asString(),
                                                                      .affects = base::castJson<base::Array<std::string>>(p["affects"]).slice(),
                                                                      .wall = wallDistance(opts->lineClear, place->x, place->y, dx, dy, speed, range),
                                                                      .held = base::none,
                                                                      .heldUnit = -1,
                                                                      .heldMs = 0,
                                                                      .passed = {},
                                                                      .drawn = 0,
                                                                      .endedMs = base::none,
                                                                      .serverId = base::none,
                                                                      .lastServerTick = -1,
                                                                      .lastServerDist = 0,
                                                                      .offX = 0,
                                                                      .offY = 0,
                                                                      .hitTick = base::none,
                                                                      .hitTarget = -1,
                                                                      .visualD = base::none,
                                                                      .lastDrawMs = 0})}));
      return;
    }
    if (n->block == "del.line_area") {
      out.push(base::make<PlanCastResult>(
          {.delay = delay,
           .piece = base::make<AreaPiece>(
               {.start = 0,
                .shape = base::make<HoloShapeLine>(
                    {.x = place->x, .y = place->y, .dx = dx, .dy = dy, .length = p["range"].asNumber(), .width = p["width"].asNumber()}),
                .startedMs = base::none})}));
      return;
    }

    if (n->block == "del.cone") {
      out.push(base::make<PlanCastResult>(
          {.delay = delay,
           .piece = base::make<AreaPiece>(
               {.start = 0,
                .shape = base::make<HoloShapeCone>(
                    {.x = place->x, .y = place->y, .dx = dx, .dy = dy, .range = p["range"].asNumber(), .angle = p["angle"].asNumber()}),
                .startedMs = base::none})}));
      return;
    }

    if (n->block == "del.nova") {
      out.push(base::make<PlanCastResult>(
          {.delay = delay,
           .piece = base::make<AreaPiece>({.start = 0,
                                           .shape = base::make<HoloShapeCircle>({.x = place->x, .y = place->y, .radius = p["radius"].asNumber()}),
                                           .startedMs = base::none})}));
      return;
    }

    if (n->block == "del.circle") {
      const auto c = atCast ? pulledIn(p["range"].asNumber()) : place;
      const double wait = ticksOf(rate, p["delay"].asNumber());
      if (wait > 0) {
        out.push(base::make<PlanCastResult>({.delay = delay,
                                             .piece = base::make<ZonePiece>({.mode = ZonePieceMode::telegraph,
                                                                             .start = 0,
                                                                             .end = wait,
                                                                             .x = c->x,
                                                                             .y = c->y,
                                                                             .radius = p["radius"].asNumber(),
                                                                             .follow = false,
                                                                             .serverId = base::none,
                                                                             .offX = 0,
                                                                             .offY = 0})}));
      } else {
        out.push(base::make<PlanCastResult>(
            {.delay = delay,
             .piece = base::make<AreaPiece>({.start = 0,
                                             .shape = base::make<HoloShapeCircle>({.x = c->x, .y = c->y, .radius = p["radius"].asNumber()}),
                                             .startedMs = base::none})}));
      }
      for (const auto& k : kidsOf(prog, n, "atPoint")) visit(k, delay + wait, c, false);
      return;
    }
    if (n->block == "wld.zone") {
      out.push(base::make<PlanCastResult>({.delay = delay,
                                           .piece = base::make<ZonePiece>({.mode = ZonePieceMode::zone,
                                                                           .start = 0,
                                                                           .end = ticksOf(rate, p["seconds"].asNumber()),
                                                                           .x = place->x,
                                                                           .y = place->y,
                                                                           .radius = p["radius"].asNumber(),
                                                                           .follow = p.get("follow").orElse(base::Json{}) == true,
                                                                           .serverId = base::none,
                                                                           .offX = 0,
                                                                           .offY = 0})}));
      return;
    }

    if (n->block == "wld.trap") {
      const auto c = atCast ? pulledIn(p["range"].asNumber()) : place;
      out.push(base::make<PlanCastResult>({.delay = delay,
                                           .piece = base::make<ZonePiece>({.mode = ZonePieceMode::trap,
                                                                           .start = 0,
                                                                           .end = ticksOf(rate, p["seconds"].asNumber()),
                                                                           .x = c->x,
                                                                           .y = c->y,
                                                                           .radius = p["radius"].asNumber(),
                                                                           .follow = false,
                                                                           .serverId = base::none,
                                                                           .offX = 0,
                                                                           .offY = 0})}));
      return;
    }
    if (n->block == "del.delay") {
      const double repeat = p["repeat"].asNumber();
      for (double i = 0; i < repeat; i++) {
        const double wait = ticksOf(rate, (p["seconds"].asNumber()) + i * (p["interval"].asNumber()));
        for (const auto& k : kidsOf(prog, n, "then")) visit(k, delay + wait, place, atCast);
      }
      return;
    }
    if (n->block == "del.target_enemy") {
      if ((p["speed"].asNumber()) > 0 && aim->target != base::none) {
        out.push(base::make<PlanCastResult>({.delay = delay,
                                             .piece = base::make<HomingPiece>({.start = 0,
                                                                               .speed = (p["speed"].asNumber()) / rate,
                                                                               .target = aim->target->id,
                                                                               .x = place->x,
                                                                               .y = place->y,
                                                                               .started = false,
                                                                               .lastTick = 0,
                                                                               .endedMs = base::none,
                                                                               .serverId = base::none})}));
      }
      return;
    }
    // Effects, movement, conditions (their branch depends on state the client cannot know for sure), and
    // anything else: the server shows them.
    return;
  };
  for (const auto& level : castLevel(prog, stage)) {
    for (const auto& k : kidsOf(prog, level->node, level->slot)) visit(k, 0, at(aim->sx, aim->sy), true);
  }
  // A channel's ticks and completion, at their times (taken back if the channel ends early).
  if (stage == 0 && prog->kind == sim::ProgramKind::channel) {
    const auto root = prog->nodes[0];
    const double secs = ticksOf(rate, root->p["seconds"].asNumber());
    const double interval = ticksOf(rate, root->p["interval"].asNumber());
    for (double t = interval; t > 0 && t < secs; t += interval)
      for (const auto& k : kidsOf(prog, root, "onTick")) visit(k, t, at(aim->sx, aim->sy), true);
    for (const auto& k : kidsOf(prog, root, "onComplete")) visit(k, secs, at(aim->sx, aim->sy), true);
  }
  return out;
}

static bool accepts(std::string side, base::Array<std::string> affects, std::string myTeam, base::Ref<DrawnUnit> u) {
  const bool enemy = u->team != myTeam;
  if (side == "enemy" && !enemy) return false;
  if (side == "ally" && enemy) return false;
  return affects.indexOf(u->kind) >= 0;
}

/** A wind-up shape fades in over the first third of the wind-up; its outline is at half strength from the start, so the area reads at once. */
double windupEaseIn(double progress) {
  const double u = base::max(0, base::min(1, progress / 0.33));
  return 0.5 + 0.5 * u * u * (3 - 2 * u);
}

CastPredictor::CastPredictor(base::Ref<CastPredictorOptions> opts) : opts{opts} {}

void CastPredictor::contact(std::string program, double target) {
  for (const auto& cast : this->casts)
    if (cast->program == program) {
      for (const auto& part : cast->pieces)
        if (const auto partShot = part.tryAs<ShotPiece>(); partShot && partShot->stopsAtUnit && partShot->heldUnit == target) {
          partShot->endedMs = -base::Infinity;
        }
    }
}

double CastPredictor::confirmTicks() {
  return 2 * this->opts->windowTicks + CONFIRM_SLACK_TICKS;
}

/** The release: the cast starts in the present. Returns the prediction. */
base::Ref<PredictedCast> CastPredictor::begin(double n, base::Ref<ProgramInfo> info, double stage, base::Ref<CastAimInfo> aim, double est,
                                              base::Opt<base::Ref<BeginRenderSync>> renderSync) {
  const double windup = ticksOf(this->opts->tickRate, info->castSeconds);
  const double channel =
      info->kind == sim::ProgramKind::channel && stage == 0 ? ticksOf(this->opts->tickRate, info->prog->nodes[0]->p["seconds"].asNumber()) : 0;
  const auto pieces = planCast(info, stage, aim, this->opts).map([&](base::Ref<PlanCastResult> entry) {
    const double delay = entry->delay;
    const auto piece = entry->piece;
    // Ticks as views count them (the tick after a step): what a cast without wind-up creates when its command
    // is applied moves in that same step; what the Program phase creates (after a wind-up or a delay) is there
    // from the next tick on (runtime.ts, objects.ts, systems/step.ts).
    piece.visit([&](const auto& part) { part->start = est + windup + delay + (windup > 0 || delay > 0 ? 1 : 0); });
    if (const auto pieceZone = piece.tryAs<ZonePiece>()) pieceZone->end += pieceZone->start;
    return piece;
  });
  const auto c = base::make<PredictedCast>({.n = n,
                                            .program = info->id,
                                            .info = info,
                                            .stage = stage,
                                            .look = info->look,
                                            .t0 = est,
                                            .windup = windup,
                                            .channel = channel,
                                            .aim = aim,
                                            .pieces = pieces,
                                            .state = PredictedCastState::pending,
                                            .takenBackMs = base::none,
                                            .applies = base::none,
                                            .window = base::none,
                                            .cutAt = base::none,
                                            .drawnEffect = false,
                                            .drawnObject = false,
                                            .renderSynced = renderSync ? base::Opt<bool>(true) : base::none,
                                            .renderUseEst = renderSync && renderSync->useEst.orElse(false) ? base::Opt<bool>(true) : base::none,
                                            .renderStartTick = renderSync ? base::Opt<double>(renderSync->startTick) : base::none,
                                            .renderHitTick = renderSync ? base::Opt<double>(renderSync->hitTick) : base::none,
                                            .renderReleased = false,
                                            .serial = ++this->nextSerial});
  this->casts.push(c);
  if (this->casts.length() > 24) this->casts.shift();
  this->stats->predicted++;
  return c;
}

/** Updates the authoritative render hit tick for a render-synced predicted cast. */
void CastPredictor::setRenderHitTick(double n, double hitTick) {
  for (const auto& c : this->casts) {
    if (c->n == n && c->renderSynced.orElse(false)) {
      c->renderHitTick = hitTick;
      return;
    }
  }
}

/** Releases a render-synced cast's instant area burst on the exact server hit frame. */
void CastPredictor::releaseRenderSynced(double n, double nowMs) {
  for (const auto& c : this->casts) {
    if (c->n == n && c->renderSynced.orElse(false)) {
      c->renderReleased = true;
      for (const auto& p : c->pieces) {
        if (const auto pArea = p.tryAs<AreaPiece>(); pArea && pArea->startedMs == base::none) pArea->startedMs = nowMs;
      }
      return;
    }
  }
}

/** Tick (present) until which the own Operative stands: the wind-up or channel of a cast that is not taken back. */
double CastPredictor::busyUntil() {
  double t = -base::Infinity;
  for (const auto& c : this->casts) {
    if (c->state == PredictedCastState::takenBack) continue;
    const double end = c->cutAt.orElse(c->t0 + c->windup + c->channel);
    if (end > t) t = end;
  }
  return t;
}

/**
   * Estimated tick before which a further cast would reach the core while an own wind-up or channel still runs
   * there (the core refuses it as busy: commands apply before the wind-up ends in the same tick). The server's
   * wind-up starts at the acknowledged tick; until the acknowledgement it is taken to start one window after the
   * release. On the client's clock, which lags the server's by the one-way delay, a cast sent from this tick on
   * arrives after the wind-up.
   */
double CastPredictor::serverBusyUntil() {
  double t = -base::Infinity;
  for (const auto& c : this->casts) {
    if (c->state == PredictedCastState::takenBack || c->windup + c->channel == 0) continue;
    const double start = c->applies.orElse(c->t0 + this->opts->windowTicks);
    const double end = c->cutAt != base::none ? *c->cutAt + this->lead(c) : start + c->windup + c->channel;
    if (end > t) t = end;
  }
  return t;
}

/** A command number assigned later (the cast waited for an earlier window to close). */
void CastPredictor::renumber(double from, double to) {
  for (const auto& c : this->casts)
    if (c->n == from) c->n = to;
}

void CastPredictor::ack(double n, double applies, double window) {
  for (const auto& c : this->casts) {
    if (c->n != n) continue;
    c->applies = applies;
    c->window = window;
  }
}

/** The lead of the prediction over the server for this cast, in ticks (0 until acknowledged). */
double CastPredictor::lead(base::Ref<PredictedCast> c) {
  return c->applies != base::none ? base::max(0, *c->applies - c->t0) : 0;
}

/**
   * The server's cast event for an own cast arrived (in a view). Returns true if a prediction stands for it: the
   * caller then does not draw the server's wind-up a second time.
   */
bool CastPredictor::confirm(base::Ref<sim::ViewEventCast> ev) {
  for (const auto& c : this->casts) {
    if (c->state != PredictedCastState::pending || c->program != ev->program) continue;
    c->state = PredictedCastState::confirmed;
    // The tick of the event is the tick the core applied the command.
    if (!c->applies.has()) c->applies = ev->tick;
    this->stats->confirmed++;
    return true;
  }
  return false;
}

/** The command was refused (by the server or the core), or dropped for a later action in its window. */
bool CastPredictor::takeBack(double n, double nowMs) {
  for (const auto& c : this->casts) {
    if (c->n != n || c->state == PredictedCastState::takenBack) continue;
    c->state = PredictedCastState::takenBack;
    c->takenBackMs = nowMs;
    this->stats->takenBack++;
    return true;
  }
  return false;
}

/** Everything not confirmed yet is taken back (the own Operative went offline). */
void CastPredictor::takeBackAll(double nowMs) {
  for (const auto& c : this->casts) {
    if (c->state == PredictedCastState::takenBack) continue;
    c->state = PredictedCastState::takenBack;
    c->takenBackMs = nowMs;
    this->stats->takenBack++;
  }
}

/**
   * The core ended a wind-up or channel of `program` without its effect (interrupted, target gone, died, rebuilt):
   * what the prediction had not created yet is taken back; what was already out stays as it is.
   */
void CastPredictor::castEnded(std::string program, double est, double nowMs) {
  for (double i = this->casts.length() - 1; i >= 0; i--) {
    const auto c = this->casts[i];
    if (c->program != program || c->state == PredictedCastState::takenBack) continue;
    const auto future = c->pieces.filter([&](Piece p) { return CL_GET(p, start) > est - this->lead(c); });
    if (future.length() == c->pieces.length()) {
      c->state = PredictedCastState::takenBack;
      c->takenBackMs = nowMs;
      this->stats->takenBack++;
    } else {
      c->pieces = c->pieces.filter([&](Piece p) { return future.indexOf(p) < 0; });
      c->cutAt = est;
    }
    return;
  }
}

/** The owner moved, attacked or stopped: a channel ends there (the core does the same, runtime.ts). */
void CastPredictor::ownerActed(double est) {
  for (const auto& c : this->casts) {
    if (c->state == PredictedCastState::takenBack || c->channel == 0) continue;
    const double end = c->t0 + c->windup + c->channel;
    if (est >= c->t0 + c->windup && est < end) {
      c->cutAt = est;
      c->pieces = c->pieces.filter([&](Piece p) { return CL_GET(p, start) <= est; });
    }
  }
}

/** Schedules exact render-tick contact for a predicted skillshot when the server's damage event arrives. */
void CastPredictor::scheduleHit(std::string program, double target, double tick) {
  for (double i = this->casts.length() - 1; i >= 0; i--) {
    const auto c = this->casts[i];
    if (c->program != program || c->state == PredictedCastState::takenBack) continue;
    for (const auto& p : c->pieces) {
      const auto pShot = p.tryAs<ShotPiece>();
      if (!pShot || !pShot->stopsAtUnit || pShot->hitTick != base::none) continue;
      pShot->hitTick = tick;
      pShot->hitTarget = target;
      // Keep the bolt visible until renderTick reaches hitTick even if onView already observed the server shot end.
      pShot->endedMs = base::none;
      pShot->held = base::none;
      pShot->heldUnit = -1;
      return;
    }
  }
}

/** True if the server's shot or zone with this handle is shown by a prediction (do not draw it again). */
bool CastPredictor::covers(double handle) {
  return this->covered.has(handle);
}

/**
   * A view arrived: matches the server's new own shots and zones to the predictions, moves the predictions onto
   * them, lets shots that waited at a unit fly on when the server's shot passed it, ends shots the server's shot
   * no longer exists for, and takes back predictions the server did not confirm in time.
   */
void CastPredictor::onView(base::Ref<sim::PlayerView> view, double est, double nowMs) {
  const double selfId = view->self->id;
  const double T = view->tick;
  if (!view->self->alive) this->takeBackAll(nowMs);
  for (const auto& c : this->casts) {
    if (c->state == PredictedCastState::pending && est - c->t0 > this->confirmTicks()) {
      c->state = PredictedCastState::takenBack;
      c->takenBackMs = nowMs;
      this->stats->takenBack++;
    }
  }
  const auto shots = base::Map<double, base::Ref<sim::EntityView>>{};
  for (const auto& e : view->entities) {
    if (e->kind == sim::EntityViewKind::projectile && (e->subtype == "program" || e->subtype == "homing") && e->sourceId == selfId)
      shots.set(e->id, e);
  }
  const auto zones = base::Map<double, base::Ref<sim::ZoneView>>{};
  for (const auto& z : view->zones)
    if (z->sourceId == selfId) zones.set(z->id, z);

  // Pieces whose server object vanished.
  for (const auto& c : this->casts) {
    for (const auto& p : c->pieces) {
      const auto pShot = p.tryAs<ShotPiece>();
      const auto pHoming = p.tryAs<HomingPiece>();
      if (!pShot && !pHoming) continue;
      const base::Null<double> serverId = pShot ? pShot->serverId : pHoming->serverId;
      if (serverId == base::none) continue;
      if (shots.has(*serverId) || (pShot ? pShot->endedMs : pHoming->endedMs) != base::none) continue;
      if (pShot) {
        // If render-tick impact is already scheduled, drawShot ends the bolt on the exact hit frame.
        if (pShot->hitTick != base::none) continue;
        // Gone before its range end: it hit something or a wall. The prediction ends where it is now (it usually
        // already waits at the unit it met).
        pShot->endedMs = nowMs;
      } else {
        pHoming->endedMs = nowMs;
      }
    }
    for (const auto& p : c->pieces) {
      const auto pZone = p.tryAs<ZonePiece>();
      if (!pZone || pZone->serverId == base::none || zones.has(*pZone->serverId)) continue;
      const double goneAt = T - this->lead(c);
      if (goneAt < pZone->end) pZone->end = base::max(est - 1, goneAt);
    }
  }

  // New server objects: claim them for predictions of the same Program.
  for (const auto& [id, e] : shots) {
    if (this->covered.has(id)) {
      this->covered.set(id, T);
      this->follow(e, T);
      continue;
    }
    if (this->known.has(id)) continue;
    this->known.add(id);
    const bool claimed = this->claimShot(e, T, est, nowMs);
    if (claimed) this->covered.set(id, T);
  }
  for (const auto& [id, z] : zones) {
    if (this->covered.has(id)) {
      this->covered.set(id, T);
      continue;
    }
    if (this->known.has(id)) continue;
    this->known.add(id);
    if (this->claimZone(z, T)) this->covered.set(id, T);
  }
  for (const auto& [id, last] : this->covered)
    if (last < T - 90) this->covered.del(id);
  if (this->known.size() > 600) {
    const auto keep = base::Array<double>::from(this->known).slice(-300);
    this->known.clear();
    for (const auto& k : keep) this->known.add(k);
  }
  // Forget predictions that are over.
  for (double i = this->casts.length() - 1; i >= 0; i--) {
    const auto c = this->casts[i];
    const bool over = c->state == PredictedCastState::takenBack ? c->takenBackMs != base::none && nowMs - *c->takenBackMs > TAKE_BACK_MS * 2
                                                                : this->finished(c, est, nowMs);
    if (over) this->casts.splice(i, 1);
  }
}

bool CastPredictor::finished(base::Ref<PredictedCast> c, double est, double nowMs) {
  if (c->renderSynced.orElse(false) && !c->renderReleased.orElse(false)) {
    return est - c->t0 > this->confirmTicks() + 20;
  }
  if (est < c->t0 + c->windup + c->channel + 2) return false;
  for (const auto& p : c->pieces) {
    if (const auto pZone = p.tryAs<ZonePiece>(); pZone && est < pZone->end + 2) return false;
    if (const auto pArea = p.tryAs<AreaPiece>(); pArea && (pArea->startedMs == base::none || nowMs - *pArea->startedMs < AREA_MS)) return false;
    const auto pShot = p.tryAs<ShotPiece>();
    const auto pHoming = p.tryAs<HomingPiece>();
    if (pShot || pHoming) {
      const base::Null<double> endedMs = pShot ? pShot->endedMs : pHoming->endedMs;
      if (endedMs == base::none || nowMs - *endedMs < END_FADE_MS * 2) return false;
    }
  }
  return c->state == PredictedCastState::confirmed || est - c->t0 > this->confirmTicks();
}

bool CastPredictor::claimShot(base::Ref<sim::EntityView> e, double T, double est, double nowMs) {
  if (e->program == base::none) return false;
  const double speed = base::sqrt(e->vx * e->vx + e->vy * e->vy);
  for (const auto& c : this->casts) {
    if (c->program != e->program || c->state == PredictedCastState::takenBack) continue;
    for (const auto& p : c->pieces) {
      if (p.is<AreaPiece>()) continue;
      const auto pShot = p.tryAs<ShotPiece>();
      const auto pHoming = p.tryAs<HomingPiece>();
      if ((pShot ? pShot->serverId : pHoming ? pHoming->serverId : p.as<ZonePiece>()->serverId) != base::none) continue;
      if (e->subtype == "homing" && pHoming) {
        pHoming->serverId = e->id;
        return true;
      }
      if (e->subtype != "program" || !pShot) continue;
      const double ux = speed > 1e-6 ? e->vx / speed : pShot->dx;
      const double uy = speed > 1e-6 ? e->vy / speed : pShot->dy;
      if (ux * pShot->dx + uy * pShot->dy < 0.8) continue;
      pShot->serverId = e->id;
      this->moveOnto(c, *pShot, e, T, nowMs);
      (void)est;
      return true;
    }
  }
  return false;
}

/** Puts a predicted shot on the server's path and timing, keeping the drawn position (the offset fades out). */
void CastPredictor::moveOnto(base::Ref<PredictedCast> c, base::Ref<ShotPiece> p, base::Ref<sim::EntityView> e, double T, double nowMs) {
  const double speedTick = base::sqrt(e->vx * e->vx + e->vy * e->vy) / this->opts->tickRate;
  if (speedTick <= 1e-6 || p->returns) return;
  const double travelled = base::max(0, p->range - e->rangeLeft);
  const double ux = (e->vx / this->opts->tickRate) / speedTick;
  const double uy = (e->vy / this->opts->tickRate) / speedTick;
  const auto before = this->shotPos(p, p->drawn);
  // The server's shot at view tick T stands for the prediction's present T - lead.
  p->ox = e->x - ux * travelled;
  p->oy = e->y - uy * travelled;
  p->dx = ux;
  p->dy = uy;
  p->speed = speedTick;
  p->start = T - this->lead(c) - travelled / speedTick;
  p->wall = wallDistance(this->opts->lineClear, p->ox, p->oy, p->dx, p->dy, p->speed, p->range);
  const auto after = this->shotPos(p, p->drawn);
  p->offX += before->x - after->x;
  p->offY += before->y - after->y;
  p->lastServerTick = T;
  p->lastServerDist = travelled;
  this->stats->corrected++;
  (void)nowMs;
}

/** A server shot already claimed: a shot that waits at a unit flies on once the server's shot is past it. */
void CastPredictor::follow(base::Ref<sim::EntityView> e, double T) {
  for (const auto& c : this->casts) {
    for (const auto& p : c->pieces) {
      const auto pShot = p.tryAs<ShotPiece>();
      if (!pShot || pShot->serverId != e->id) continue;
      const double travelled = base::max(0, pShot->range - e->rangeLeft);
      pShot->lastServerTick = T;
      pShot->lastServerDist = travelled;
      if (pShot->held != base::none && travelled > *pShot->held + PASSED_MARGIN) {
        pShot->passed.push(pShot->heldUnit);
        pShot->held = base::none;
        pShot->heldUnit = -1;
        this->stats->resumed++;
      }
      return;
    }
  }
}

bool CastPredictor::claimZone(base::Ref<sim::ZoneView> z, double T) {
  if (z->program == base::none) return false;
  for (const auto& c : this->casts) {
    if (c->program != z->program || c->state == PredictedCastState::takenBack) continue;
    for (const auto& p : c->pieces) {
      const auto pZone = p.tryAs<ZonePiece>();
      if (!pZone || pZone->serverId != base::none || base::str(pZone->mode) != base::str(z->kind)) continue;
      if (!pZone->follow && base::inexact::hypot(pZone->x - z->x, pZone->y - z->y) > pZone->radius + 2.5) continue;
      pZone->serverId = z->id;
      if (!pZone->follow) {
        pZone->offX += pZone->x - z->x;
        pZone->offY += pZone->y - z->y;
        pZone->x = z->x;
        pZone->y = z->y;
      }
      // The server's zone at view tick T stands for the prediction's present T - lead.
      if (z->ticksLeft != base::none)
        pZone->end = T - this->lead(c) + *z->ticksLeft;
      else
        pZone->end = base::Infinity;
      this->stats->corrected++;
      return true;
    }
  }
  return false;
}

base::Ref<ShotPosResult> CastPredictor::shotPos(base::Ref<ShotPiece> p, double d) {
  return base::make<ShotPosResult>({.x = p->ox + p->dx * d, .y = p->oy + p->dy * d});
}

/**
   * One frame: hands every predicted shape to `out`. `self` is the drawn own Operative, `units` the drawn units
   * (other than the own Operative) a shot may meet, `unitAt` the drawn position of a unit by handle.
   */
base::Ref<DrawReport> CastPredictor::draw(double est, double nowMs, base::Null<base::Ref<DrawSelf>> self, base::Array<base::Ref<DrawnUnit>> units,
                                          base::Fn<base::Null<base::Ref<DrawUnitAtResult>>(double id)> unitAt, double color,
                                          base::Fn<void(HoloShape shape, base::Ref<HoloStyle> style, base::Opt<Piece> shot)> out,
                                          base::Opt<double> renderTick) {
  const auto report = base::make<DrawReport>({.effect = {}, .object = {}});
  const double dtMs = this->lastFrameMs > 0 ? base::min(100, nowMs - this->lastFrameMs) : 16;
  this->lastFrameMs = nowMs;
  const double decay = base::inexact::pow(0.5, dtMs / SMOOTH_HALF_LIFE_MS);
  for (const auto& c : this->casts) {
    const double fade =
        c->state == PredictedCastState::takenBack && c->takenBackMs != base::none ? base::max(0, 1 - (nowMs - *c->takenBackMs) / TAKE_BACK_MS) : 1;
    if (fade <= 0) continue;
    const bool refused = c->state == PredictedCastState::takenBack;
    bool effect = false;
    bool object = false;
    // Wind-up, then the channel ring, at the drawn Operative. The wind-up stays up to the tick its objects appear.
    const double windEnd = c->t0 + c->windup;
    if (c->renderSynced.orElse(false) && c->renderStartTick != base::none && c->renderHitTick != base::none &&
        (c->renderUseEst.orElse(false) || renderTick != base::none)) {
      const double clk = c->renderUseEst.orElse(false) ? est : *renderTick;
      if (self && c->windup > 0 && !c->renderReleased.orElse(false) && clk < *c->renderHitTick && (c->cutAt == base::none || est < *c->cutAt)) {
        const base::Null<base::Ref<DrawUnitAtResult>> target = c->aim->target ? unitAt(c->aim->target->id) : base::none;
        const auto st = c->info->stages[base::min(c->stage, c->info->stages.length() - 1)];
        const bool named = c->aim->target != base::none && (st->aim == StageInfoAim::enemy || st->aim == StageInfoAim::ally);
        const double span = base::max(1, *c->renderHitTick - *c->renderStartTick);
        const double progress = base::max(0, base::min(1, (clk - *c->renderStartTick) / span));
        const base::Null<base::Ref<WindupShapesTarget>> fallback =
            c->aim->target ? base::Null<base::Ref<WindupShapesTarget>>(
                                 base::make<WindupShapesTarget>({.x = c->aim->target->x, .y = c->aim->target->y, .r = c->aim->target->radius}))
                           : base::none;
        const double windOpacity = named ? 0.68 : 0.22;
        for (const auto& s :
             windupShapes(st->shape, base::make<WindupShapesCaster>({.x = self->x, .y = self->y, .r = self->r}),
                          base::make<WindupShapesAim>({.x = c->aim->ax, .y = c->aim->ay}),
                          target ? base::make<WindupShapesTarget>({.x = target->x, .y = target->y, .r = target->r}) : fallback, named)) {
          out(s,
              base::make<HoloStyle>({.color = color,
                                     .look = *base::enumFrom<HoloLook>(base::str(c->look)),
                                     .opacity = windOpacity * fade * windupEaseIn(progress),
                                     .progress = progress,
                                     .invalid = refused}),
              base::none);
        }
        effect = true;
      }
      for (const auto& p : c->pieces) {
        if (p.is<AreaPiece>()) {
          if (!c->renderReleased.orElse(false) && clk < *c->renderHitTick) continue;
        } else if (est < CL_GET(p, start)) {
          continue;
        }
        const bool drew = this->drawPiece(c, p, est, nowMs, decay, self, units, unitAt, color, fade, refused, out, renderTick);
        if (drew) {
          effect = true;
          object = true;
        }
      }
    } else {
      if (self && c->windup > 0 && est >= c->t0 && est < windEnd + 1 && (c->cutAt == base::none || est < *c->cutAt)) {
        const base::Null<base::Ref<DrawUnitAtResult>> target = c->aim->target ? unitAt(c->aim->target->id) : base::none;
        const auto st = c->info->stages[base::min(c->stage, c->info->stages.length() - 1)];
        const bool named = c->aim->target != base::none && (st->aim == StageInfoAim::enemy || st->aim == StageInfoAim::ally);
        const double progress = base::max(0, base::min(1, (est - c->t0) / c->windup));
        const base::Null<base::Ref<WindupShapesTarget>> fallback =
            c->aim->target ? base::Null<base::Ref<WindupShapesTarget>>(
                                 base::make<WindupShapesTarget>({.x = c->aim->target->x, .y = c->aim->target->y, .r = c->aim->target->radius}))
                           : base::none;
        for (const auto& s :
             windupShapes(st->shape, base::make<WindupShapesCaster>({.x = self->x, .y = self->y, .r = self->r}),
                          base::make<WindupShapesAim>({.x = c->aim->ax, .y = c->aim->ay}),
                          target ? base::make<WindupShapesTarget>({.x = target->x, .y = target->y, .r = target->r}) : fallback, named)) {
          out(s,
              base::make<HoloStyle>({.color = color,
                                     .look = *base::enumFrom<HoloLook>(base::str(c->look)),
                                     .opacity = 0.6 * fade * windupEaseIn(progress),
                                     .progress = progress,
                                     .invalid = refused}),
              base::none);
        }
        effect = true;
      }
      if (self && c->channel > 0 && est >= windEnd && est < windEnd + c->channel && (c->cutAt == base::none || est < *c->cutAt)) {
        out(base::make<HoloShapeRing>({.x = self->x, .y = self->y, .inner = self->r + 0.3, .outer = self->r + 0.55}),
            base::make<HoloStyle>(
                {.color = color, .look = HoloLook::none, .opacity = 0.7 * fade, .progress = (est - windEnd) / c->channel, .invalid = refused}),
            base::none);
        effect = true;
      }
      for (const auto& p : c->pieces) {
        if (est < CL_GET(p, start)) continue;
        const bool drew = this->drawPiece(c, p, est, nowMs, decay, self, units, unitAt, color, fade, refused, out, renderTick);
        if (drew) {
          effect = true;
          object = true;
        }
      }
    }
    if (effect && !c->drawnEffect) {
      c->drawnEffect = true;
      report->effect.push(c->n);
    }
    if (object && !c->drawnObject) {
      c->drawnObject = true;
      report->object.push(c->n);
    }
  }
  return report;
}

bool CastPredictor::drawPiece(base::Ref<PredictedCast> c, Piece p, double est, double nowMs, double decay, base::Null<base::Ref<DrawSelf>> self,
                              base::Array<base::Ref<DrawnUnit>> units, base::Fn<base::Null<base::Ref<DrawUnitAtResult>>(double id)> unitAt,
                              double color, double fade, bool refused,
                              base::Fn<void(HoloShape shape, base::Ref<HoloStyle> style, base::Opt<Piece> shot)> out, base::Opt<double> renderTick) {
  switch (CL_GET(p, kind)) {
    case PieceTag::area: {
      const auto area = p.as<AreaPiece>();
      if (!area->startedMs.has()) area->startedMs = nowMs;
      const double age = nowMs - *area->startedMs;
      if (age >= AREA_MS) return false;
      out(area->shape,
          base::make<HoloStyle>({.color = color,
                                 .look = *base::enumFrom<HoloLook>(base::str(c->look)),
                                 .opacity = 0.9 * (1 - age / AREA_MS) * fade,
                                 .invalid = refused}),
          p);
      return true;
    }
    case PieceTag::zone: {
      const auto zone = p.as<ZonePiece>();
      if (est >= zone->end) return false;
      zone->offX *= decay;
      zone->offY *= decay;
      const double x = zone->follow && self ? self->x : zone->x + zone->offX;
      const double y = zone->follow && self ? self->y : zone->y + zone->offY;
      if (zone->mode == ZonePieceMode::telegraph) {
        const double total = base::max(1, zone->end - zone->start);
        out(base::make<HoloShapeCircle>({.x = x, .y = y, .radius = zone->radius}),
            base::make<HoloStyle>({.color = color,
                                   .look = *base::enumFrom<HoloLook>(base::str(c->look)),
                                   .opacity = 0.7 * fade,
                                   .progress = base::max(0, base::min(1, (est - zone->start) / total)),
                                   .invalid = refused}),
            p);
      } else {
        out(base::make<HoloShapeCircle>({.x = x, .y = y, .radius = zone->radius}),
            base::make<HoloStyle>({.color = color,
                                   .look = *base::enumFrom<HoloLook>(base::str(c->look)),
                                   .opacity = (zone->mode == ZonePieceMode::trap ? 0.45 : 0.6) * fade,
                                   .invalid = refused}),
            p);
      }
      return true;
    }
    case PieceTag::homing: {
      const auto homing = p.as<HomingPiece>();
      if (homing->endedMs != base::none && nowMs - *homing->endedMs >= END_FADE_MS) return false;
      const auto t = unitAt(homing->target);
      if (!homing->started) {
        homing->started = true;
        homing->lastTick = est;
        if (self) {
          homing->x = self->x;
          homing->y = self->y;
        }
      }
      if (homing->endedMs == base::none) {
        if (!t) {
          homing->endedMs = nowMs;
        } else {
          const double step = homing->speed * base::max(0, est - homing->lastTick);
          const double dx = t->x - homing->x;
          const double dy = t->y - homing->y;
          const double d = base::sqrt(dx * dx + dy * dy);
          if (d - t->r <= step) {
            // Arrived: it fades at the unit's edge, without an impact (the hit is the server's).
            const double k = base::max(0, d - t->r * 0.6) / base::max(1e-6, d);
            homing->x += dx * k;
            homing->y += dy * k;
            homing->endedMs = nowMs;
          } else if (d > 1e-6) {
            homing->x += (dx / d) * step;
            homing->y += (dy / d) * step;
          }
        }
      }
      homing->lastTick = est;
      const double a = homing->endedMs != base::none ? 1 - (nowMs - *homing->endedMs) / END_FADE_MS : 1;
      const double tx = t ? t->x - homing->x : 1;
      const double ty = t ? t->y - homing->y : 0;
      const double td = base::truthyOr(base::sqrt(tx * tx + ty * ty), 1);
      out(base::make<HoloShapeBolt>({.x = homing->x, .y = homing->y, .dx = tx / td, .dy = ty / td, .width = 0.6}),
          base::make<HoloStyle>(
              {.color = color, .look = *base::enumFrom<HoloLook>(base::str(c->look)), .opacity = base::max(0, a) * fade, .invalid = refused}),
          p);
      return true;
    }
    case PieceTag::shot: {
      const auto shot = p.as<ShotPiece>();
      return this->drawShot(c, shot, est, nowMs, decay, self, units, unitAt, color, fade, refused, out, renderTick);
    }
  }
}

bool CastPredictor::drawShot(base::Ref<PredictedCast> c, base::Ref<ShotPiece> p, double est, double nowMs, double decay,
                             base::Null<base::Ref<DrawSelf>> self, base::Array<base::Ref<DrawnUnit>> units,
                             base::Fn<base::Null<base::Ref<DrawUnitAtResult>>(double id)> unitAt, double color, double fade, bool refused,
                             base::Fn<void(HoloShape shape, base::Ref<HoloStyle> style, base::Opt<Piece> shot)> out, base::Opt<double> renderTick) {
  p->offX *= decay;
  p->offY *= decay;
  if (base::abs(p->offX) < 1e-3) p->offX = 0;
  if (base::abs(p->offY) < 1e-3) p->offY = 0;
  const double end = base::min(p->range, p->wall);
  double d = base::max(0, p->speed * (est - p->start));
  bool returning = false;
  double rx = 0;
  double ry = 0;
  bool renderPaced = false;
  if (renderTick != base::none && p->stopsAtUnit && !p->returns && !refused) {
    const double elapsedTicks = p->lastDrawMs > 0 ? base::max(0, (nowMs - p->lastDrawMs) * this->opts->tickRate / 1000) : 0;
    p->lastDrawMs = nowMs;
    if (p->hitTick != base::none) {
      if (*renderTick >= *p->hitTick) {
        if (!p->endedMs.has()) p->endedMs = nowMs;
        return false;
      }
      const auto t = unitAt(p->hitTarget);
      const double targetD = t ? base::max(0, base::min(end, (t->x - p->ox) * p->dx + (t->y - p->oy) * p->dy - t->r * 0.78))
                               : base::min(end, p->visualD.orElse(p->drawn));
      const double cur = p->visualD.orElse(base::min(p->drawn, targetD));
      const double rem = base::max(0.01, *p->hitTick - *renderTick - 0.35);
      const double frac = elapsedTicks / (rem + elapsedTicks);
      d = cur + base::max(0, targetD - cur) * frac;
      p->visualD = d;
      p->drawn = base::max(p->drawn, d);
      renderPaced = true;
    } else if (p->endedMs == base::none) {
      const auto upcoming = this->firstUnit(p, 0, end, units, c->aim->team);
      if (upcoming) {
        const double estHitRender = p->start + base::max(this->opts->windowTicks, this->lead(c)) + upcoming->at / base::max(1e-4, p->speed);
        const double cur = p->visualD.orElse(base::min(d, upcoming->at * 0.25));
        const double rem = base::max(1.5, estHitRender - *renderTick);
        const double frac = elapsedTicks / (rem + elapsedTicks);
        d = base::min(upcoming->at, cur + base::max(0, upcoming->at - cur) * frac);
        p->visualD = d;
        p->drawn = base::max(p->drawn, d);
        renderPaced = true;
      } else if (p->visualD != base::none) {
        const double step = base::max(p->speed * base::max(elapsedTicks, 0.5), (base::min(end, d) - *p->visualD) * 0.35);
        d = base::min(base::min(end, d), *p->visualD + base::max(0, step));
        p->visualD = d;
        if (d >= end) {
          d = end;
          if (!p->endedMs.has()) p->endedMs = nowMs;
        }
        p->drawn = base::max(p->drawn, d);
        renderPaced = true;
      }
    }
  }
  if (p->returns && d > p->range && self) {
    // The way back leads to the drawn Operative.
    returning = true;
    const auto tip = this->shotPos(p, p->range);
    const double back = d - p->range;
    const double bx = self->x - tip->x;
    const double by = self->y - tip->y;
    const double bd = base::sqrt(bx * bx + by * by);
    if (back >= bd) {
      if (p->endedMs == base::none) p->endedMs = nowMs;
      rx = self->x;
      ry = self->y;
    } else {
      rx = tip->x + (bx / bd) * back;
      ry = tip->y + (by / bd) * back;
    }
  }
  if (!returning && !renderPaced) {
    if (d >= end && !(p->returns && end >= p->range)) {
      d = end;
      if (p->endedMs == base::none) p->endedMs = nowMs;
    } else if (d >= end) {
      d = end;
    }
    // A shot that stops at the first unit waits where it would meet one.
    if (p->stopsAtUnit && p->held == base::none && p->endedMs == base::none && !refused) {
      const auto hit = this->firstUnit(p, p->drawn, d, units, c->aim->team);
      if (hit) {
        p->held = hit->at;
        p->heldUnit = hit->id;
        p->heldMs = nowMs;
      }
    }
    if (p->held != base::none) d = base::min(d, *p->held);
    p->drawn = base::max(p->drawn, d);
  }
  double alpha = 1;
  if (p->endedMs != base::none) alpha = 1 - (nowMs - *p->endedMs) / END_FADE_MS;
  if (p->held != base::none) alpha = base::min(alpha, 1 - (nowMs - p->heldMs) / END_FADE_MS);
  if (alpha <= 0) return false;
  const auto pos = returning ? base::make<ShotPosResult>({.x = rx, .y = ry}) : this->shotPos(p, d);
  double dx = p->dx;
  double dy = p->dy;
  if (returning && self) {
    const double bx = self->x - pos->x;
    const double by = self->y - pos->y;
    const double bd = base::truthyOr(base::sqrt(bx * bx + by * by), 1);
    dx = bx / bd;
    dy = by / bd;
  }
  out(base::make<HoloShapeBolt>({.x = pos->x + p->offX, .y = pos->y + p->offY, .dx = dx, .dy = dy, .width = p->width}),
      base::make<HoloStyle>({.color = color, .look = *base::enumFrom<HoloLook>(base::str(c->look)), .opacity = alpha * fade, .invalid = refused}),
      Piece(p));
  return true;
}

/** The first unit the shot would touch between distances `from` and `to` (entry distance), or null. */
base::Null<base::Ref<FirstUnitResult>> CastPredictor::firstUnit(base::Ref<ShotPiece> p, double from, double to,
                                                                base::Array<base::Ref<DrawnUnit>> units, std::string team) {
  base::Null<base::Ref<FirstUnitResult>> best = base::none;
  const double half = p->width / 2;
  for (const auto& u : units) {
    if (p->passed.indexOf(u->id) >= 0 || !accepts(p->side, p->affects, team, u)) continue;
    const double rx = u->x - p->ox;
    const double ry = u->y - p->oy;
    const double along = rx * p->dx + ry * p->dy;
    const double across = base::abs(rx * p->dy - ry * p->dx);
    const double reach = half + u->radius;
    if (across > reach) continue;
    const double entry = base::max(0, along - base::sqrt(reach * reach - across * across));
    if (along + u->radius < from || entry > to) continue;
    const double at = base::max(from, entry);
    if (!best || at < best->at) best = base::make<FirstUnitResult>({.id = u->id, .at = at});
  }
  return best;
}

}  // namespace cl::client
