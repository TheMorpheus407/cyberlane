// The seam's Frame filled from a stepped match: the reference of native/client/frame/ (frame, entities, self).
// The fields and their names are those of native/client/view/*.h; an enum is written as its enumerator's name, a
// `float` field is rounded to single precision here as the C++ assignment does, times are seconds on the display
// clock (ticks / tick rate). What the browser client decided inside its drawing code (units.ts, bars.ts,
// actionbar.ts, effects.ts) and the seam wants decided by the logic is decided here; each such rule says where its
// numbers come from.
//
// Parts the first cut leaves empty are listed in port/design/port-client.md with the file that fills each
// (frame/hud, frame/shop, frame/editor, frame/screens, frame/audio, frame/bars for the bars' sizes).
#define ShotContactsSample ShotContactsSample
#include "client/game/vfxShotContacts.h"
#undef ShotContactsSample

#include "client/frame/frame.h"

#include "base/inexact.h"
#include "client/game/guide/chargeWaitModel.h"
#include "client/game/hitFeedbackModel.h"
#include "client/game/objectives.h"
#include "client/game/predict.h"
#include "client/game/vfxLastHitModel.h"
#include "sim/content/data.h"
#include "sim/types.h"

namespace cl::client {

static double f(double x);
static Json v2(double x, double y);
static base::Record<std::string> KIND();
static base::Record<std::string> STATUS();
static base::Record<std::string> ZONE();
static base::Record<std::string> SHAPE();
static base::Record<std::string> SOURCE();
static std::string cap(std::string s);
static Json predictedShot(double id, std::string subtype, sim::TeamName team, double x, double y, double dx, double dy, double target, double source,
                          std::string program, double presence = 1);
namespace frame {
static double approach(double current, double target, double seconds, double rate);
}  // namespace frame
static double channelSeconds(base::Ref<ProgramInfo> info);
static double shapeRange(base::Null<base::Ref<StageInfo>> st);
static double shapeLength(base::Null<base::Ref<StageInfo>> st);
static double shapeWidth(base::Null<base::Ref<StageInfo>> st);
static double shapeAngleRadians(base::Null<base::Ref<StageInfo>> st);
static double shapeRadius(base::Null<base::Ref<StageInfo>> st);
static bool shapeBlink(base::Null<base::Ref<StageInfo>> st);
static std::string aimShapeName(base::Null<base::Ref<StageInfo>> st);
static double dashLengthOf(base::Null<base::Ref<StageInfo>> st, double fromX, double fromY, double toX, double toY);
static bool isUltimateProgram(base::Ref<ProgramInfo> info, double slot, double stage);
static Json programLookJson(base::Ref<ProgramInfo> info, double owner, double slot, double stage);
static double buffLeft(base::Ref<Match> m, std::string name, double ticksLeft);
static double f(double x) {
  return base::inexact::fround(x);
}
static Json v2(double x, double y) {
  return {{"x", f(x)}, {"y", f(y)}};
}
/** The seam's ids for what the client predicts (frame.h: ">= 1,000,000,000"); casts follow the shots. */
constexpr double OWN_CAST_ID = 1'500'000'000;
/** The white band of recent loss (entities.h, Bar::recentLoss; bars.ts): held, then drained by this share of the bar per second. */
constexpr double LOSS_HOLD_SECONDS = 0.22;
constexpr double LOSS_DRAIN_PER_SECOND = 0.9;
/** Attacks in a row count as a combo while they follow each other within this (entities.h, Action::combo). */
constexpr double COMBO_SECONDS = 1.85;
/** A cast holds its body this long past its release: an attack that is not yet released waits (figureAnim.ts prepAttack). */
constexpr double CAST_HOLD_SECONDS = 0.14;
/**
 * The own Uplink: how long past its predicted end the channel is held for the view that takes the Operative home, and
 * how long a cut one counts as broken (game.ts syncUplinks, in ticks).
 */
constexpr double UPLINK_GRACE_TICKS = 12;
constexpr double UPLINK_CUT_TICKS = 6;
/** A unit this close to its attacker's edge is struck, not shot at (game.ts releaseAttack). */
constexpr double MELEE_REACH = 1.2;
/** How fast the body's concealment follows the flag (entities.h, Entity::concealed; concealModel.ts approach). */
constexpr double CONCEAL_RATE = 8;
/**
 * How long a fallen body stays listed with the action Dead (entities.h, ActionKind::Dead): an Operative until its
 * respawn if that is earlier, every other unit for the time its fall takes.
 */
constexpr double DEAD_OPERATIVE_SECONDS = 4;
constexpr double DEAD_UNIT_SECONDS = 1.6;
/**
 * How strongly an enemy structure's range ring shows (entities.h, Structure::rangeShown; game.ts frame, "Range
 * circles"): while it targets the own Operative, and while the own Operative is within its range and this margin.
 */
constexpr double RANGE_SHOWN_TARGETED = 0.95;
constexpr double RANGE_SHOWN_NEAR = 0.3;
constexpr double RANGE_NEAR_MARGIN = 4;
static base::Record<std::string> KIND() {
  static thread_local const base::Record<std::string> value = {{"operative", "Operative"},   {"drone", "Drone"},   {"neutral", "Neutral"},
                                                               {"projectile", "Projectile"}, {"pickup", "Pickup"}, {"sensor", "Sensor"}};
  return value;
}
static base::Record<std::string> STATUS() {
  static thread_local const base::Record<std::string> value = {
      {"slow", "Slow"},   {"haste", "Haste"},   {"stun", "Stun"},      {"root", "Root"}, {"airborne", "Airborne"},
      {"buff", "Buff"},   {"debuff", "Debuff"}, {"shield", "Shield"},  {"dot", "Dot"},   {"hot", "Hot"},
      {"stack", "Stack"}, {"reveal", "Reveal"}, {"empower", "Empower"}};
  return value;
}
static base::Record<std::string> ZONE() {
  static thread_local const base::Record<std::string> value = {
      {"zone", "Zone"}, {"telegraph", "Telegraph"}, {"trap", "Trap"},   {"barrier", "Barrier"}, {"portal", "Portal"},
      {"wall", "Wall"}, {"pickup", "Pickup"},       {"smoke", "Smoke"}, {"brush", "Brush"},     {"time_stop", "TimeStop"}};
  return value;
}
static base::Record<std::string> SHAPE() {
  static thread_local const base::Record<std::string> value = {{"self", "Self"},     {"target", "Target"}, {"line", "Line"}, {"cone", "Cone"},
                                                               {"circle", "Circle"}, {"nova", "Nova"},     {"move", "Move"}};
  return value;
}
static base::Record<std::string> SOURCE() {
  static thread_local const base::Record<std::string> value = {
      {"basicAttack", "BasicAttack"}, {"program", "Program"}, {"daemon", "Daemon"},       {"dot", "Dot"},     {"summon", "Summon"},
      {"reflect", "Reflect"},         {"world", "World"},     {"structure", "Structure"}, {"drone", "Drone"}, {"neutral", "Neutral"}};
  return value;
}
static std::string cap(std::string s) {
  return !s.empty() ? base::toUpperCase(base::charAt(s, 0)) + base::slice(s, 1) : s;
}
static double pickupTicksOf(base::Ref<protocol::MatchStart> match) {
  const double ticks = objectiveRules(base::castJson<base::Ref<ObjectiveRulesBalance>>(base::toJson(match->balance)))->pickupTicks.orElse(0);
  return ticks != 0 ? ticks : 900;
}
static base::Opt<double> relayFirstTickOf(base::Ref<protocol::MatchStart> match) {
  return objectiveRules(base::castJson<base::Ref<ObjectiveRulesBalance>>(base::toJson(match->balance)))->relayFirstTick;
}
FrameBuilder::FrameBuilder(base::Ref<protocol::MatchStart> match)
    : match(match), pickupTicks(pickupTicksOf(match)), relayFirstTick(relayFirstTickOf(match)) {}
std::string FrameBuilder::relation(sim::ViewTeam team, double id, double selfId) {
  if (id == selfId) return "Self";
  if (team == sim::ViewTeam::N) return "Neutral";
  return base::str(team) == base::str(match->team) ? "Ally" : "Enemy";
}
std::string FrameBuilder::teamName(sim::ViewTeam team) {
  return team == sim::ViewTeam::N ? "Neutral" : base::str(team);
}
static Json BLANK_ACTION() {
  return Json{{"releaseAt", 0},  {"endsAt", 0}, {"target", -1},  {"aim", v2(0, 0)},   {"reach", 0},        {"program", ""},
              {"shape", "None"}, {"combo", 0},  {"progress", 0}, {"anticipation", 0}, {"predicted", false}};
}

void FrameBuilder::fall(double id, double when, bool operative) {
  const auto body = listed.get(id);
  fallen.set(id, base::make<Fallen>({.startedAt = when,
                                     .endsAt = when + (operative ? DEAD_OPERATIVE_SECONDS : DEAD_UNIT_SECONDS),
                                     .body = body.has() ? base::Null<Json>(*body) : base::Null<Json>(base::none)}));
}

base::Ref<Track> FrameBuilder::track(double id, double x, double y, double integrity) {
  auto t = tracks.get(id);
  if (!t) {
    t = base::make<Track>(
        {x, y, 0, 1, newSpeedTrack(), integrity, 0, 0, {}, 0, 0, 0, false, 0, 0, -base::Infinity, -base::Infinity, base::none, -base::Infinity, 0});
    tracks.set(id, *t);
  }
  t->seen = frameNo;
  return *t;
}
namespace {
class BeatHandlers : public BeatH {
 public:
  BeatHandlers(base::Map<double, base::Ref<Track>> tracks, base::Fn<double(base::Null<double>)> time, double selfId, double ownClock, double now)
      : tracks(tracks), time(time), selfId(selfId), ownClock(ownClock), now(now) {}
  void startAction(double id, Json action) override {
    const auto t = tracks.get(id);
    if (!t) return;
    // An attack does not take a cast's place before the cast's release + 0.14 s, unless its own release is reached
    // (figureAnim.ts prepAttack); it waits (action()). The own Operative's times are the prediction's.
    const auto clock = id == selfId ? ownClock : now;
    if (action["kind"] == "Attack" && clock < t->castUntil && clock < action["releaseAt"].asNumber()) {
      t->pending = action;
      return;
    }
    t->pending = base::none;
    t->serial++;
    t->action = action.clone();
    t->action.set("serial", t->serial);
  }
  void face(double id, double x, double y) override {
    const auto t = tracks.get(id);
    if (!t) return;
    const auto dx = x - t->x;
    const auto dy = y - t->y;
    const auto d = base::sqrt(dx * dx + dy * dy);
    if (d > 1e-3) {
      t->facingX = dx / d;
      t->facingY = dy / d;
    }
  }
  double combo(double id, double when, bool melee) override {
    const auto t = tracks.get(id);
    if (!t) return 0;
    if (melee) {
      t->comboMelee = when - t->lastMeleeAt <= COMBO_SECONDS ? t->comboMelee + 1 : 0;
      t->lastMeleeAt = when;
    } else {
      t->comboRanged = when - t->lastRangedAt <= COMBO_SECONDS ? t->comboRanged + 1 : 0;
      t->lastRangedAt = when;
    }
    t->combo = melee ? t->comboMelee : t->comboRanged;
    t->melee = melee;
    return t->combo;
  }
  double at(base::Null<double> tick) override { return time(tick); }

 private:
  const base::Map<double, base::Ref<Track>> tracks;
  const base::Fn<double(base::Null<double>)> time;
  const double selfId;
  const double ownClock;
  const double now;
};
}  // namespace
/** One frame of a match. `seconds`: real time since the frame before; `rttMs`: the connection's round trip. */
Json FrameBuilder::build(base::Ref<Match> m, base::Ref<MatchFrame> fr, double seconds, double rttMs, bool connected) {
  frameNo++;
  const double rate = match->tickRate;
  const auto view = fr->view;
  const auto shown = fr->shown;
  const auto selfId = view->self->id;
  const auto now = fr->renderTick / rate;
  const auto at = [&](base::Null<double> tick) {
    return tick.has() ? *tick / rate : 0;
  };
  const auto focus = m->predictor->target.has() ? m->predictor->target : view->self->targetId;
  // ---- Beats first: an attack or a cast turns its unit and starts its action in the same frame.
  const base::Array<Json> events;
  for (const auto& b : fr->beats) beat(m, fr, b, events, base::create<BeatHandlers>(tracks, at, selfId, fr->est / rate, now));
  uplinks(m, fr, now, events);
  // ---- Entities.
  const base::Array<Json> entities;
  const auto push = [&](base::Ref<sim::EntityView> e, double x, double y, double dx, double dy, double integrity, bool own) {
    const auto t = track(e->id, x, y, integrity);
    const auto dist = base::inexact::hypot(x - t->x, y - t->y);
    const auto speed = drawnSpeed(t->speed, dist, seconds);
    t->x = x;
    t->y = y;
    if (own) {
      t->facingX = fr->self->facingX;
      t->facingY = fr->self->facingY;
    } else if (dx != 0 || dy != 0) {
      t->facingX = dx;
      t->facingY = dy;
    }
    // The white band: what the bar lost, held and then drained.
    if (integrity < t->integrity) {
      t->loss += t->integrity - integrity;
      t->lossHeldUntil = now + LOSS_HOLD_SECONDS;
    } else if (now >= t->lossHeldUntil) {
      t->loss = base::max(0, t->loss - LOSS_DRAIN_PER_SECOND * e->maxIntegrity * seconds);
    }
    t->integrity = integrity;
    const auto hiddenFlag = own ? fr->self->concealed : e->hidden;
    t->concealed = frame::approach(t->concealed, hiddenFlag ? 1 : 0, seconds, CONCEAL_RATE);
    const auto relation = this->relation(e->team, e->id, selfId);
    const auto unit = e->kind == sim::EntityViewKind::operative || e->kind == sim::EntityViewKind::drone || e->kind == sim::EntityViewKind::neutral;
    const auto action = this->action(m, fr, e, t, own, speed, now);
    const auto roster = match->roster.get(e->seat);
    entities.push(Json{
        {"id", e->id},
        {"kind", KIND()[base::str(e->kind)]},
        {"subtype", e->kind == sim::EntityViewKind::operative ? (roster ? base::str(roster->figure) : e->subtype) : e->subtype},
        {"team", teamName(e->team)},
        {"relation", relation},
        {"seat", e->seat},
        {"lane", e->lane.orElse("")},
        {"pos", v2(x, y)},
        {"facing", v2(t->facingX, t->facingY)},
        {"travel", own ? (m->predictor->moving ? v2(t->facingX, t->facingY) : v2(0, 0)) : v2(dx, dy)},
        {"speed", f(speed)},
        {"radius", f(e->radius)},
        {"presence", 1},
        {"action", action},
        {"integrity", f(integrity)},
        {"maxIntegrity", f(e->maxIntegrity)},
        {"shield", f(e->shield)},
        {"moveSpeed", f(e->moveSpeed)},
        {"disabled", e->disabled},
        {"rooted", e->rooted},
        {"inert", e->inert},
        {"hidden", hiddenFlag},
        {"concealed", f(t->concealed)},
        {"decoy", e->kind == sim::EntityViewKind::operative && e->sourceId != base::none && e->seat < 0},
        {"predicted", false},
        {"statuses", e->effects.map([&](base::Ref<sim::EffectView> s) -> base::Json {
           return Json{{"kind", STATUS().get(s->kind).orElse(s->hostile ? "Debuff" : "Buff")},
                       {"rules", s->kind},
                       {"name", s->name},
                       {"value", f(s->value)},
                       {"endsAt", s->ticksLeft == base::none ? 0 : at(shown->tick + *s->ticksLeft)},
                       {"hostile", s->hostile}};
         })},
        {"buffs", e->buffs.map([&](base::Ref<sim::BuffView> b) -> base::Json {
           return Json{{"name", b->name}, {"endsAt", at(shown->tick + b->ticksLeft)}, {"left", f(buffLeft(m, b->name, b->ticksLeft))}};
         })},
        {"targetId", e->targetId.orElse(-1)},
        {"sourceId", e->sourceId.orElse(-1)},
        {"program", e->program.orElse("")},
        {"rangeLeft", f(e->rangeLeft)},
        {"expiresAt", e->kind == sim::EntityViewKind::pickup ? at(shown->tick + e->expiresIn) : 0},
        {"lasts", e->kind == sim::EntityViewKind::pickup ? pickupTicks / rate : 0},
        {"buffLasts", e->kind == sim::EntityViewKind::pickup ? (e->buffs.length() > 0 ? e->buffs[0]->ticksLeft : 0) / rate : 0},
        {"dropped", e->kind == sim::EntityViewKind::pickup && e->subtype == "dropped"},
        {"bar", Json{{"shown", (unit && !e->inert) || e->kind == sim::EntityViewKind::sensor},
                     {"integrity", f(integrity)},
                     {"maxIntegrity", f(e->maxIntegrity)},
                     {"segments", e->kind == sim::EntityViewKind::operative ? base::round(e->maxIntegrity / 100) : 0},
                     {"recentLoss", f(t->loss)},
                     {"width", 0},
                     {"thickness", 0},
                     {"above", 0},
                     {"lastHitMark", m->lastHitMarker() && e->kind == sim::EntityViewKind::drone && relation == "Enemy" && e->maxIntegrity > 0
                                         ? f(base::min(1, view->self->attackDamage / e->maxIntegrity))
                                         : 0},
                     {"attackCharge", f(e->attackCharge)},
                     {"rank", own                                         ? "Own"
                              : e->id == focus                            ? "Focus"
                              : e->kind == sim::EntityViewKind::operative ? "Operative"
                                                                          : "Other"},
                     {"dimmed", false},
                     {"label", e->kind == sim::EntityViewKind::operative ? (roster ? roster->name : "") : ""}}},
        {"ring",
         Json{{"shown", unit}, {"radius", f(e->radius)}, {"hovered", (fr->hovered && fr->hovered->id == e->id)}, {"targeted", e->id == focus}}}});
  };
  for (const auto& o : fr->others) push(o->state->e, o->state->x, o->state->y, o->state->dx, o->state->dy, o->integrity, false);
  if (fr->self) {
    const auto e = *view->entities.find([&](base::Ref<sim::EntityView> x) { return x->id == selfId; });
    push(e, fr->self->x, fr->self->y, 0, 0, fr->self->integrity, true);
  }
  // The own basic shots in flight, ahead of the server (AttackFlights).
  for (const auto& s : m->attackPred->shots) {
    if (s->withdrawn != base::none) continue;
    entities.push(predictedShot(OWN_SHOT_ID + s->firedTick, "basic", match->team, s->x, s->y, s->dx, s->dy, s->target, selfId, ""));
  }
  // The own casts ahead of the server: a bolt is a shot in flight; areas are zones (below).
  const base::Array<Json> zones{};
  for (const auto& z : shown->zones) {
    // An own zone that a predicted one stands for is not shown twice (game.ts:2960).
    if (m->castPred->covers(z->id)) continue;
    zones.push(Json{{"id", z->id},
                    {"kind", ZONE()[base::str(z->kind)]},
                    {"team", teamName(z->team)},
                    {"relation", this->relation(z->team, -1, selfId)},
                    {"pos", v2(z->x, z->y)},
                    {"radius", f(z->radius)},
                    {"startedAt", 0},
                    {"endsAt", z->ticksLeft == base::none ? 0 : at(shown->tick + *z->ticksLeft)},
                    {"predicted", false},
                    {"follows", z->follows},
                    {"stopsMove", cap(base::str(z->stopsMove))},
                    {"stopsShots", cap(base::str(z->stopsShots))},
                    {"sourceId", z->sourceId.orElse(-1)},
                    {"program", z->program.orElse("")}});
  }
  for (const auto& p : fr->predicted) {
    // Wind-up shapes and channel rings (piece == none) are drawn from CastStart and ActionKind::Channel;
    // instant areas (AreaPiece) are burst-drawn on wind-up release in ProgramFx.
    if (!p->piece.has()) continue;
    const double id = OWN_CAST_ID + p->castSerial * 32 + p->pieceIndex;
    const double presence = base::max(0.0, base::min(1.0, p->style->opacity.orElse(1.0)));
    if (p->piece->is<ShotPiece>()) {
      if (const auto bolt = p->shape.tryAs<HoloShapeBolt>()) {
        entities.push(predictedShot(id, "program", match->team, bolt->x, bolt->y, bolt->dx, bolt->dy, -1, selfId, p->program, presence));
      }
    } else if (p->piece->is<HomingPiece>()) {
      const auto homing = p->piece->as<HomingPiece>();
      if (const auto bolt = p->shape.tryAs<HoloShapeBolt>()) {
        entities.push(predictedShot(id, "homing", match->team, bolt->x, bolt->y, bolt->dx, bolt->dy, homing->target, selfId, p->program, presence));
      }
    } else if (p->piece->is<ZonePiece>()) {
      const auto zone = p->piece->as<ZonePiece>();
      if (const auto circle = p->shape.tryAs<HoloShapeCircle>()) {
        const std::string kind = zone->mode == ZonePieceMode::telegraph ? "Telegraph" : zone->mode == ZonePieceMode::trap ? "Trap" : "Zone";
        const double startedAt = base::max(0.001, now - (fr->est - zone->start) / rate);
        const double endsAt = now + (zone->end - fr->est) / rate;
        zones.push(Json{{"id", id},
                        {"kind", kind},
                        {"team", base::str(match->team)},
                        {"relation", "Ally"},
                        {"pos", v2(circle->x, circle->y)},
                        {"radius", f(circle->radius)},
                        {"startedAt", startedAt},
                        {"endsAt", endsAt},
                        {"predicted", true},
                        {"follows", zone->follow},
                        {"stopsMove", "None"},
                        {"stopsShots", "None"},
                        {"sourceId", selfId},
                        {"program", p->program}});
      }
    }
  }
  // The fallen: a unit the view no longer lists lies where it was listed last, with the action Dead, until its
  // body is removed. While the view still lists it, it is shown as the view has it.
  const base::Map<double, Json> present;
  for (const auto& e : entities) present.set(e["id"].asNumber(), e);
  const base::Array<double> gone{};
  for (const auto& [id, d] : fallen) {
    const auto live = present.get(id);
    if (live.has()) {
      d->body = *live;
      continue;
    }
    if (!d->body.has()) {
      if (now >= d->endsAt) gone.push(id);
      continue;
    }
    const Json body = *d->body;
    const std::string kind = body["kind"].asString();
    if (now >= d->endsAt || (kind != "Operative" && kind != "Drone" && kind != "Neutral")) {
      gone.push(id);
      continue;
    }
    const Json action = BLANK_ACTION();
    action.assign(Json{{"kind", "Dead"}, {"startedAt", d->startedAt}, {"endsAt", d->endsAt}, {"serial", body["action"]["serial"].asNumber() + 1}});
    const Json bar = body["bar"].asObject().clone();
    bar.assign(Json{{"shown", false}, {"integrity", 0}, {"recentLoss", 0}, {"attackCharge", 0}});
    const Json ring = body["ring"].asObject().clone();
    ring.assign(Json{{"shown", false}, {"hovered", false}, {"targeted", false}});
    const Json dead = body.clone();
    dead.assign(Json{{"travel", v2(0, 0)},
                     {"speed", 0},
                     {"integrity", 0},
                     {"shield", 0},
                     {"hidden", false},
                     {"statuses", base::Json(base::JsonArray{})},
                     {"buffs", base::Json(base::JsonArray{})},
                     {"targetId", -1},
                     {"action", action},
                     {"bar", bar},
                     {"ring", ring}});
    entities.push(dead);
  }
  for (const auto& id : gone) fallen.del(id);
  listed = present;
  entities.sort([](Json a, Json b) { return a["id"].asNumber() - b["id"].asNumber(); });
  for (const auto& [id, t] : tracks)
    if (t->seen < frameNo - 1) tracks.del(id);
  // ---- Structures, objectives, players.
  const auto structures = shown->structures.map([&](base::Ref<sim::StructureView> s) {
    const auto target = s->targetId.has() ? m->lastPos.get(*s->targetId) : base::none;
    const auto d = target ? base::inexact::hypot(target->x - s->x, target->y - s->y) : 0;
    const auto relation = s->team == match->team ? "Ally" : "Enemy";
    // The range ring (game.ts frame, "Range circles"): a tower that targets you; enemy towers you approach.
    double rangeShown = 0;
    if (s->team != match->team && s->status == sim::StructureViewStatus::up) {
      const auto targetingMe = s->targetId.has() && *s->targetId == selfId;
      const auto away = base::inexact::hypot(s->x - m->predictor->x, s->y - m->predictor->y);
      const auto reach = s->attackRange + m->predictor->radius;
      if (targetingMe)
        rangeShown = RANGE_SHOWN_TARGETED;
      else if (view->self->alive && away < reach + RANGE_NEAR_MARGIN)
        rangeShown = RANGE_SHOWN_NEAR;
    }
    return Json{{"id", s->id},
                {"mapId", s->mapId},
                {"team", base::str(s->team)},
                {"relation", relation},
                {"kind", s->kind},
                {"lane", s->lane.orElse("")},
                {"pos", v2(s->x, s->y)},
                {"radius", f(s->radius)},
                {"attackRange", f(s->attackRange)},
                {"status", cap(base::str(s->status))},
                {"vulnerable", s->vulnerable},
                {"backOnlineAt", at(s->backOnlineTick)},
                {"visible", s->visible},
                {"integrity", f(s->integrity.orElse(0))},
                {"maxIntegrity", f(s->maxIntegrity)},
                {"targetId", s->targetId.orElse(-1)},
                {"aim", target && d > 1e-3 ? v2((target->x - s->x) / d, (target->y - s->y) / d) : v2(0, 1)},
                {"rangeShown", f(rangeShown)},
                {"bar", Json{{"shown", s->status == sim::StructureViewStatus::up && s->visible},
                             {"integrity", f(s->integrity.orElse(0))},
                             {"maxIntegrity", f(s->maxIntegrity)},
                             {"segments", 0},
                             {"dimmed", !s->visible},
                             {"rank", "Other"}}}};
  });
  const auto objectives = shown->objectives.map([&](base::Ref<sim::ObjectiveView> o) {
    // The Relay before its start: when it opens (objectives.ts worldStateFromView, opensAt); 0 otherwise.
    const bool closed = o->type == sim::ObjectiveViewType::relay && !o->up && relayFirstTick.has() && shown->tick < *relayFirstTick;
    return Json{{"id", o->id},
                {"type", cap(base::str(o->type))},
                {"pos", v2(o->x, o->y)},
                {"radius", f(o->radius)},
                {"entityId", o->entityId},
                {"visible", o->visible},
                {"up", o->up},
                {"opensAt", closed ? at(*relayFirstTick) : 0},
                {"owned", o->owner != base::none},
                {"owner", o->owner.has() ? base::str(*o->owner) : "Neutral"},
                {"ownerRelation", o->owner == base::none    ? "Neutral"
                                  : o->owner == match->team ? "Ally"
                                                            : "Enemy"},
                {"lockedUntil", at(o->lockedUntilTick)},
                {"captureRadius", f(o->captureRadius)},
                {"capturing", o->capturingTeam != base::none},
                {"capturingRelation", o->capturingTeam == base::none    ? "Neutral"
                                      : o->capturingTeam == match->team ? "Ally"
                                                                        : "Enemy"},
                {"captureProgress", f(o->captureProgress.orElse(0))},
                {"respawnAt", at(o->respawnTick)},
                {"lane", o->lane.orElse("")}};
  });
  const auto players = match->roster.map([&](base::Ref<protocol::RosterEntry> r) {
    const auto player = view->players.get(r->seat);
    return Json{{"seat", r->seat},
                {"team", base::str(r->team)},
                {"relation", r->seat == match->seat   ? "Self"
                             : r->team == match->team ? "Ally"
                                                      : "Enemy"},
                {"name", r->name},
                {"figure", base::str(r->figure)},
                {"bot", r->bot != base::none},
                {"entity", player ? player->entityId : -1}};
  });
  // ---- Programs of every public build, own borrowed Programs and the innate Uplink (frame.h ProgramLook).
  const base::Array<Json> programLooks{};
  const base::Set<std::string> seenPrograms{};
  const auto pushLook = [&](double owner, base::Null<base::Ref<ProgramInfo>> info, double slot, double stage) {
    if (!info) return;
    const std::string key = base::cat(owner, ":", (*info)->id);
    if (seenPrograms.has(key)) return;
    seenPrograms.add(key);
    programLooks.push(programLookJson(*info, owner, slot, stage));
  };
  for (const auto& def : view->self->build->programs) {
    const auto info = m->book->info(base::toJson(def));
    if (!info) continue;
    pushLook(match->seat, info, m->slotOf((*info)->id), m->stageNow((*info)->id, info)->stage);
  }
  for (const auto& state : view->self->programs) {
    const auto borrowed = state->borrowed.orElse(base::none);
    if (!borrowed) continue;
    const auto info = m->book->info(base::toJson(*borrowed));
    if (!info) continue;
    pushLook(match->seat, info, m->slotOf((*info)->id), m->stageNow((*info)->id, info)->stage);
  }
  for (const auto& player : view->players) {
    if (player->seat == match->seat) continue;
    for (const auto& def : player->build->programs) {
      pushLook(player->seat, m->book->info(base::toJson(def)), -1, 0);
    }
  }
  if (m->book->uplink) pushLook(-1, m->book->uplink, -1, 0);
  // ---- Fog: the values are compared by their sum and count (a frame is not the place for 20,000 numbers).
  double fogSum = 0;
  for (double i = 0; i < m->fog->value.length(); i++) fogSum += m->fog->value[i];
  if (fogSum != this->fogSum) {
    this->fogSum = fogSum;
    fogRevision++;
  }
  return Json{{"screen", "Match"},
              {"now", now},
              {"delta", seconds},
              {"tick", base::floor(fr->renderTick)},
              {"serverTick", base::floor(fr->est)},
              {"ping", f(rttMs)},
              {"connected", connected},
              {"map", Json{{"id", match->mapId},
                           {"mode", match->modeId},
                           {"width", f(match->map->width)},
                           {"height", f(match->map->height)},
                           {"viewerIsB", match->team == sim::TeamName::B}}},
              {"players", base::toJson(players)},
              {"programs", base::toJson(programLooks)},
              {"self", self(m, fr, now, at)},
              {"entities", base::toJson(entities)},
              {"structures", base::toJson(structures)},
              {"zones", base::toJson(zones)},
              {"objectives", base::toJson(objectives)},
              {"fog", Json{{"cols", m->fog->cols}, {"rows", m->fog->rows}, {"cell", 1}, {"sum", f(fogSum)}, {"revision", fogRevision}}},
              {"events", base::toJson(events)}};
}
/**
   * The Uplinks of this frame (game.ts syncUplinks, uplinkState.ts): every visible Operative that channels a Program
   * that takes its owner home is sampled, the own one from the prediction and the others from the view at render
   * time, and the tracker says which channels run and what began, broke, left and arrived.
   */
base::Array<base::Ref<ActiveUplinkChannel>> FrameBuilder::uplinkChannels() {
  return uplinkTracker->channels;
}

void FrameBuilder::uplinks(base::Ref<Match> m, base::Ref<MatchFrame> fr, double now, base::Array<Json> events) {
  const double rate = match->tickRate;
  const auto view = fr->view;
  const auto selfId = view->self->id;
  const base::Array<base::Ref<UplinkUnitSample>> samples;
  const base::Map<double, base::Ref<UplinkProgram>> programs;
  // 1. The own Operative: the predicted cast, or the server's channel where nothing was predicted (a reconnect).
  bool channeling = false;
  bool broken = false;
  double total = 0;
  double remaining = 0;
  base::Null<double> departing = base::none;
  for (const auto& b : fr->beats) {
    if (CL_GET(b, kind) != MatchBeatTag::event) continue;
    const auto ev = b.as<MatchBeatEvent>()->ev;
    if (ev.is<sim::ViewEventDeath>()) {
      uplinkTracker->noteDeath(ev.as<sim::ViewEventDeath>()->entity);
    } else if (ev.is<sim::ViewEventCastEnded>()) {
      const auto ended = ev.as<sim::ViewEventCastEnded>();
      const auto info = m->ownProgram(view, ended->program);
      if (info && info->recall) {
        broken = true;
        uplinkCutTick = base::max(uplinkCutTick, ended->tick);
      }
    }
  }
  const auto selfCasting = view->tick < uplinkCutTick ? base::none : view->self->casting;
  const auto selfServerInfo =
      selfCasting && selfCasting->kind == sim::CastingViewKind::channel ? m->ownProgram(view, selfCasting->program) : base::none;
  const bool selfServerRecall = selfServerInfo && selfServerInfo->recall;
  for (const auto& c : m->castPred->casts) {
    if (!c->info->recall || c->channel <= 0 || c->state == PredictedCastState::takenBack || uplinkDeparted == c->n) continue;
    const auto from = c->t0 + c->windup;
    const auto end = from + c->channel;
    if (c->cutAt != base::none) {
      if (fr->est >= from && fr->est < *c->cutAt + UPLINK_CUT_TICKS) broken = true;
      continue;
    }
    if (fr->est >= from && fr->est < end + UPLINK_GRACE_TICKS) {
      channeling = true;
      total = c->channel / rate;
      if (selfServerRecall && selfCasting && selfCasting->program == c->program) {
        const double drift = base::max(0, fr->est - view->tick);
        remaining = base::max(0, (selfCasting->ticksLeft - drift) / rate);
      } else {
        remaining = base::max(0, (end - fr->est) / rate);
      }
      departing = c->n;
      programs.set(selfId, base::make<UplinkProgram>({.program = c->program, .predicted = c->state == PredictedCastState::pending}));
      break;
    }
  }
  if (broken) channeling = false;
  if (!channeling && !broken && selfServerRecall && selfCasting) {
    channeling = true;
    total = m->ticks(channelSeconds(*selfServerInfo)) / rate;
    remaining = base::max(0, (selfCasting->ticksLeft - base::max(0, fr->est - view->tick)) / rate);
    programs.set(selfId, base::make<UplinkProgram>({.program = selfCasting->program, .predicted = false}));
  }
  // The Operative already stands in its base: the channel closes, and the tracker tells the departure and the arrival.
  const auto own = uplinkTracker->channels.find([&](base::Ref<ActiveUplinkChannel> ch) { return ch->active && ch->unitId == selfId; });
  if (channeling && own && base::inexact::hypot(m->predictor->visualX() - own->x, m->predictor->visualY() - own->y) > 8) {
    channeling = false;
    uplinkDeparted = departing;
  }
  samples.push(base::make<UplinkUnitSample>({.id = selfId,
                                             .figureId = base::none,
                                             .teamColor = 0,
                                             .enemy = false,
                                             .own = true,
                                             .alive = view->self->alive,
                                             .x = m->predictor->visualX(),
                                             .y = m->predictor->visualY(),
                                             .channeling = channeling,
                                             .broken = broken,
                                             .totalSeconds = total,
                                             .remainingSeconds = remaining}));
  // 2. Everybody else that is seen, at render time.
  for (const auto& o : fr->others) {
    const auto e = o->state->e;
    if (e->kind != sim::EntityViewKind::operative) continue;
    const auto uplink = e->casting && m->channelOf(view, e) == ChannelOfResult::uplink;
    double all = 0;
    double left = 0;
    if (uplink && e->casting) {
      const auto info = m->infoOf(e->seat, e->casting->program);
      all = info ? m->ticks(channelSeconds(*info)) / rate : 0;
      left = base::max(0, (fr->shown->tick + e->casting->ticksLeft) / rate - now);
      programs.set(e->id, base::make<UplinkProgram>({.program = e->casting->program, .predicted = false}));
    }
    samples.push(base::make<UplinkUnitSample>({.id = e->id,
                                               .figureId = base::none,
                                               .teamColor = 0,
                                               .enemy = base::str(e->team) != base::str(match->team),
                                               .own = false,
                                               .alive = true,
                                               .x = o->state->x,
                                               .y = o->state->y,
                                               .channeling = uplink,
                                               .totalSeconds = all,
                                               .remainingSeconds = left}));
  }
  const base::Set<double> fresh;
  uplinkTransitions = uplinkTracker->update(now, samples);
  for (const auto& tr : uplinkTransitions) {
    events.push(
        Json{{"at", now}, {"tick", -1}, {"type", "Uplink"}, {"entity", tr->unitId}, {"step", cap(base::str(tr->kind))}, {"pos", v2(tr->x, tr->y)}});
    if (tr->kind == UplinkTransitionKind::start)
      fresh.add(tr->unitId);
    else
      uplinkSince.del(tr->unitId);
  }
  uplinkNow = base::Map<double, base::Ref<UplinkNow>>{};
  for (const auto& ch : uplinkTracker->channels) {
    if (!ch->active) continue;
    if (fresh.has(ch->unitId)) uplinkSince.set(ch->unitId, now - (ch->totalSeconds - ch->remainingSeconds));
    const auto p = programs.get(ch->unitId);
    uplinkNow.set(ch->unitId, base::make<UplinkNow>({.startedAt = uplinkSince.get(ch->unitId).orElse(ch->startedAt),
                                                     .remaining = ch->remainingSeconds,
                                                     .progress = ch->progress,
                                                     .anticipation = ch->anticipation,
                                                     .program = p ? p->program : "",
                                                     .predicted = p ? p->predicted : false,
                                                     .fresh = fresh.has(ch->unitId)}));
  }
}
/**
   * What a body is doing (entities.h, Action). The own Operative's comes from the prediction (the cast it began,
   * the attack that has started), everybody else's from the view at render time: `casting` is a wind-up or a
   * channel with its end, a stun or a knock-up holds the body, a body that moved is moving. An attack is started by
   * its beat (beat()) and lasts until the hit or the projectile's launch; it then falls back to this.
   */
Json FrameBuilder::action(base::Ref<Match> m, base::Ref<MatchFrame> fr, base::Ref<sim::EntityView> e, base::Ref<Track> t, bool own, double speed,
                          double now) {
  const auto rate = match->tickRate;
  if (t->pending.has()) {
    const auto clock = own ? fr->est / rate : now;
    if (clock >= t->castUntil || clock >= (*t->pending)["releaseAt"].asNumber()) {
      t->serial++;
      const auto next = t->pending->clone();
      next.set("serial", t->serial);
      t->action = next;
      t->pending = base::none;
    }
  }
  const auto keep = t->action;
  std::string kind = "Idle";
  Json fields;
  // An Uplink's channel is the tracker's (uplinks()), for the own Operative and for everybody else.
  const auto up = uplinkNow.get(e->id);
  const auto cast = own ? m->castPred->casts.find([&](base::Ref<PredictedCast> c) {
    return c->state != PredictedCastState::takenBack && fr->est < c->cutAt.orElse(c->t0 + c->windup + c->channel) && fr->est >= c->t0 &&
           !(c->info->recall && c->channel > 0 && fr->est >= c->t0 + c->windup);
  })
                        : base::none;
  if (up) {
    kind = "Uplink";
    fields = Json{{"startedAt", up->startedAt},  {"endsAt", now + up->remaining},       {"program", up->program},
                  {"progress", f(up->progress)}, {"anticipation", f(up->anticipation)}, {"predicted", up->predicted}};
  } else if (cast) {
    const auto from = cast->t0 + cast->windup;
    const auto st = cast->info->stages[base::min(cast->stage, cast->info->stages.length() - 1)];
    if (fr->est < from) {
      kind = "Cast";
      fields = Json{{"startedAt", cast->t0 / rate},
                    {"releaseAt", from / rate},
                    {"endsAt", from / rate},
                    {"program", cast->program},
                    {"shape", SHAPE().get(base::str(CL_GET(st->shape, kind))).orElse("None")},
                    {"target", cast->aim->target ? cast->aim->target->id : -1},
                    {"aim", v2(cast->aim->ax, cast->aim->ay)},
                    {"predicted", cast->state == PredictedCastState::pending}};
    } else {
      const double end = cast->cutAt.orElse(from + cast->channel);
      const auto progress = cast->channel > 0 ? base::min(1, (fr->est - from) / cast->channel) : 1;
      kind = "Channel";
      fields = Json{{"startedAt", from / rate}, {"endsAt", end / rate}, {"program", cast->program},
                    {"progress", f(progress)},  {"anticipation", 0},    {"predicted", cast->state == PredictedCastState::pending}};
    }
  } else if (e->casting && !(e->casting->kind == sim::CastingViewKind::channel && m->channelOf(fr->view, e) == ChannelOfResult::uplink)) {
    const auto info = m->infoOf(e->seat, e->casting->program);
    const auto ends = (fr->shown->tick + e->casting->ticksLeft) / rate;
    if (e->casting->kind == sim::CastingViewKind::windup) {
      kind = "Cast";
      fields = Json{{"releaseAt", ends},
                    {"endsAt", ends},
                    {"program", e->casting->program},
                    {"shape", SHAPE().get(info ? base::str(CL_GET(info->shape, kind)) : "").orElse("None")},
                    {"aim", v2(e->casting->x.orElse(e->x), e->casting->y.orElse(e->y))}};
    } else {
      const auto total = info ? m->ticks(channelSeconds(*info)) / rate : 0;
      const auto left = base::max(0, ends - now);
      kind = "Channel";
      fields = Json{{"endsAt", ends},
                    {"program", e->casting->program},
                    {"progress", f(total > 0 ? base::min(1, base::max(0, 1 - left / total)) : 0)},
                    {"anticipation", 0}};
    }
  } else if (e->effects.some([](base::Ref<sim::EffectView> s) { return s->kind == "stun" || s->kind == "airborne"; }))
    kind = "Stunned";
  else if (e->disabled)
    kind = "Displaced";
  else if (keep.get("kind").orElse({}) == "Attack" && keep.get("endsAt").orElse(0).asNumber() > now)
    return t->action;
  else if (fr->view->winner.has() && base::str(*fr->view->winner) == base::str(e->team))
    kind = "Victory";
  else if (own ? m->predictor->moving : speed > 0.05)
    kind = "Move";
  if (kind == "Cast") t->castUntil = fields["releaseAt"].asNumber() + CAST_HOLD_SECONDS;
  if (keep.get("kind").orElse({}) != kind || (fields.has("program") && fields["program"] != t->action.get("program").orElse({})) ||
      (up && up->fresh)) {
    t->serial++;
    t->action =
        Json{{"kind", kind}, {"serial", t->serial}, {"startedAt", now}, {"releaseAt", 0}, {"endsAt", 0},   {"target", -1},      {"aim", v2(0, 0)},
             {"reach", 0},   {"program", ""},       {"shape", "None"},  {"combo", 0},     {"progress", 0}, {"anticipation", 0}, {"predicted", false}};
    t->action.assign(fields);
  } else {
    const auto next = t->action.clone();
    next.assign(fields);
    next.set("startedAt", fields.get("startedAt").orElse(t->action.get("startedAt").orElse({})));
    t->action = next;
  }
  return t->action;
}
Json FrameBuilder::self(base::Ref<Match> m, base::Ref<MatchFrame> fr, double now, base::Fn<double(base::Null<double>)> at) {
  const auto s = fr->view->self;
  const auto rate = match->tickRate;
  const base::Array<Json> route;
  const auto r = m->predictor->route();
  for (double i = 0; i + 1 < r.length(); i += 2) route.push(v2(r[i], r[i + 1]));
  const auto order = !s->alive                                     ? "None"
                     : m->predictor->mode == PredictorMode::attack ? "Attack"
                     : m->predictor->mode == PredictorMode::move   ? (s->attackMove ? "AttackMove" : "Move")
                                                                   : "None";
  Json aim = Json{{"shown", false}, {"slot", -1}, {"shape", "None"}, {"from", v2(0, 0)}, {"to", v2(0, 0)},  {"range", 0},
                  {"width", 0},     {"angle", 0}, {"radius", 0},     {"valid", false},   {"snapTarget", -1}};
  if (fr->aim && fr->self) {
    const auto a = fr->aim;
    const auto slotted = m->slots.get(a->slot).orElse(base::none);
    const auto prog = m->ownProgram(fr->view, slotted.has() ? *slotted : m->uplinkId().orElse(""));
    const base::Null<base::Ref<StageInfo>> st =
        prog ? prog->stages[base::min(m->stageNow(prog->id, prog)->stage, prog->stages.length() - 1)] : base::Ref<StageInfo>{};
    const auto cmd = a->result->cmd;
    const auto t = a->result->target;
    const auto ptr = m->pointerPos();
    const double aimX = t ? t->x : cmd ? cmd->x.orElse(fr->self->x) : (ptr && ptr->onMap ? ptr->x : fr->self->x);
    const double aimY = t ? t->y : cmd ? cmd->y.orElse(fr->self->y) : (ptr && ptr->onMap ? ptr->y : fr->self->y);
    aim = Json{{"shown", true},
               {"slot", a->slot},
               {"shape", aimShapeName(st)},
               {"from", v2(fr->self->x, fr->self->y)},
               {"to", v2(aimX, aimY)},
               {"range", f(shapeRange(st))},
               {"width", f(shapeWidth(st))},
               {"angle", f(shapeAngleRadians(st))},
               {"radius", f(shapeRadius(st))},
               {"valid", a->result->reason == base::none},
               {"snapTarget", t ? t->id : -1}};
  } else if (m->aMode && fr->self) {
    // The own range while an attack-move is placed (game.ts frame, "Range circles").
    const auto extra = base::max(0, m->predictor->radius - 0.5);
    aim = aim.clone();
    aim.assign(Json{{"shown", true},
                    {"shape", "Nova"},
                    {"from", v2(fr->self->x, fr->self->y)},
                    {"to", v2(fr->self->x, fr->self->y)},
                    {"range", f(m->predictor->range + extra + 0.5)},
                    {"valid", true}});
  }
  const auto slot = [&](double index, base::Null<std::string> id, bool uplink) -> Json {
    const auto info = id.has() && !id->empty() ? m->ownProgram(fr->view, *id) : base::none;
    const auto state = id.has() && !id->empty() ? s->programs.find([&](base::Ref<sim::ProgramStateView> p) { return p->id == *id; }) : base::none;
    if (!id.has() || id->empty() || !info || !state)
      return Json{{"slot", index}, {"uplink", uplink}, {"id", ""}, {"name", ""}, {"lock", "None"}, {"charges", 0}, {"maxCharges", 0}};
    const auto st = m->stageNow(*id, info);
    const auto stage = info->stages[base::min(st->stage, info->stages.length() - 1)];
    const auto charges = m->chargesOf(*id);
    const auto lock = m->slotLock(*id, *info, fr->view, st->stage);
    const auto castAt = m->castAt.get(index);
    // The next charge: the time left from the fill the slot shows (chargeWaitModel's count, unrounded), from the tick
    // of the view that fill is of; 0 while every charge is there or the charge comes from anything but time.
    const auto fill = charges < state->charges ? 0 : state->fill;
    const auto recharge = charges < state->maxCharges ? rechargeSecondsLeft(*info, fill, s->effects, rate) : base::none;
    return Json{{"slot", index},
                {"uplink", uplink},
                {"id", *id},
                {"name", info->name},
                {"lock", lock == base::none ? "None" : cap(*lock)},
                {"stages", info->stages.length()},
                {"shape", SHAPE().get(base::str(CL_GET(stage->shape, kind))).orElse("None")},
                {"range", f(shapeRange(stage))},
                {"width", f(shapeWidth(stage))},
                {"angle", f(shapeAngleRadians(stage))},
                {"radius", f(shapeRadius(stage))},
                {"charges", charges},
                {"maxCharges", state->maxCharges},
                {"fill", f(fill)},
                {"chargeReadyAt", recharge.has() ? at(fr->view->tick) + *recharge : 0},
                {"stage", st->stage > 0 ? st->stage + 1 : 0},
                {"stageStartedAt", st->stage > 0 ? now + (st->left - st->total) / rate : 0},
                {"stageEndsAt", st->stage > 0 ? now + st->left / rate : 0},
                {"on", state->on},
                {"bandwidthCost", f(info->cost->bandwidth)},
                {"energyCost", f(info->cost->energy)},
                {"integrityCost", f(info->cost->integrity)},
                {"creditsCost", f(info->cost->credits)},
                {"ready", lock == base::none},
                {"blocked", lock.orElse("")},
                {"queued", (fr->queued && fr->queued->slot == index)},
                {"borrowed", (state->borrowed.has() && state->borrowed->has())},
                {"castAt", castAt == base::none ? 0 : *castAt / 1000}};
  };
  const auto programs = fr->slots.map([&](base::Null<std::string> id, double i) { return slot(i, id, false); });
  if (m->uplinkId().has()) programs.push(slot(UPLINK_SLOT, m->uplinkId(), true));
  return Json{
      {"entity", s->id},
      {"seat", s->seat},
      {"team", base::str(s->team)},
      {"alive", s->alive},
      {"respawnAt", s->alive ? 0 : at(fr->view->tick + s->respawnIn)},
      {"integrity", Json{{"value", f(fr->self ? fr->self->integrity : s->integrity)}, {"max", f(s->maxIntegrity)}, {"ratePerSecond", f(s->regen)}}},
      {"bandwidth", Json{{"value", f(s->bandwidth)}, {"max", f(s->maxBandwidth)}, {"ratePerSecond", f(s->bandwidthRegen)}}},
      {"energy", Json{{"value", f(s->energy)}, {"max", f(s->maxEnergy)}, {"ratePerSecond", f(s->energyRegen)}}},
      {"shield", f(s->shield)},
      {"compute", f(s->compute)},
      {"credits", f(s->credits)},
      {"buildPrice", f(s->buildPrice)},
      {"revision", s->revision},
      {"attackDamage", f(s->attackDamage)},
      {"attackRange", f(s->attackRange)},
      {"attackInterval", f(s->attackCooldown / rate)},
      {"attackReadyAt", at(fr->view->tick + s->attackReadyIn)},
      {"moveSpeed", f(s->moveSpeed)},
      {"visionRange", f(s->visionRange)},
      {"plating", f(s->plating)},
      {"firewall", f(s->firewall)},
      {"projectileSpeed", f(s->projectileSpeed)},
      {"resilience", f(s->resilience)},
      {"critChance", f(s->critChance)},
      {"lifesteal", f(s->lifesteal)},
      {"kineticPen", f(s->kineticPen)},
      {"techPen", f(s->techPen)},
      {"healPower", f(s->healPower)},
      {"rechargeHaste", f(s->rechargeHaste)},
      {"inBase", s->inBase},
      {"inCover", s->inCover},
      {"hidden", fr->self ? fr->self->concealed : s->hidden},
      {"canShop", s->canShop},
      {"order", order},
      {"targetId", m->predictor->target.orElse(-1)},
      {"route", base::toJson(route)},
      {"hasOrderPoint", m->orderPoint != base::none && m->orderPoint->kind != MatchOrderPointKind::refused},
      {"orderPoint", m->orderPoint ? v2(m->orderPoint->x, m->orderPoint->y) : v2(0, 0)},
      {"orderAt", m->orderPoint    ? m->orderPoint->at / 1000
                  : m->orderTarget ? m->orderTarget->at / 1000
                                   : 0},
      {"orderMark", m->orderPoint ? cap(base::str(m->orderPoint->kind)) : "None"},
      {"orderTarget", m->orderTarget ? m->orderTarget->id : -1},
      {"aim", aim},
      {"programs", base::toJson(programs)}};
}
/** One beat in the seam's shape (events.h). */
void FrameBuilder::beat(base::Ref<Match> m, base::Ref<MatchFrame> fr, MatchBeat beatValue, base::Array<Json> out, base::Ref<BeatH> h) {
  const auto rate = match->tickRate;
  const auto selfId = fr->view->self->id;
  const double when = CL_GET(beatValue, at) / rate;
  const auto add = [&](std::string type, double tick, Json body) {
    Json entry{{"at", when}, {"tick", tick}, {"type", type}};
    entry.assign(body);
    return out.push(entry);
  };
  const auto pos = [&](base::Null<double> id) {
    const auto p = id.has() ? m->lastPos.get(*id) : base::none;
    return p ? v2(p->x, p->y) : v2(0, 0);
  };
  const auto blank = BLANK_ACTION();
  switch (CL_GET(beatValue, kind)) {
    case MatchBeatTag::toast: {
      const auto b = beatValue.as<MatchBeatToast>();
      add("Toast", -1, Json{{"text", b->text}});
      return;
    }
    case MatchBeatTag::relocation: {
      const auto b = beatValue.as<MatchBeatRelocation>();
      add("Relocation", -1, Json{{"from", v2(b->fromX, b->fromY)}, {"to", v2(b->toX, b->toY)}});
      return;
    }
    case MatchBeatTag::ownDown: {
      const auto b = beatValue.as<MatchBeatOwnDown>();
      const auto roster = match->roster.get(match->seat);
      fall(selfId, when, true);
      add("Death", -1,
          Json{{"entity", selfId},
               {"kind", "Operative"},
               {"subtype", roster ? base::str(roster->figure) : ""},
               {"relation", "Self"},
               {"pos", v2(b->x, b->y)}});
      return;
    }
    case MatchBeatTag::ownRespawn: {
      const auto b = beatValue.as<MatchBeatOwnRespawn>();
      fallen.del(selfId);
      add("Respawn", -1, Json{{"entity", selfId}, {"pos", v2(b->x, b->y)}});
      return;
    }
    case MatchBeatTag::retracted: {
      const auto b = beatValue.as<MatchBeatRetracted>();
      add("PredictionRetracted", -1, Json{{"entity", selfId}, {"n", b->n}});
      return;
    }
    case MatchBeatTag::attackWindup: {
      const auto b = beatValue.as<MatchBeatAttackWindup>();
      const auto sp = m->lastPos.get(selfId);
      const auto tp = m->lastPos.get(b->target);
      const auto reach = sp && tp ? base::inexact::hypot(tp->x - sp->x, tp->y - sp->y) - sp->radius - tp->radius : 0;
      const auto melee = sp != base::none && tp != base::none && reach <= MELEE_REACH;
      const auto c = h->combo(selfId, when, melee);
      if (tp) h->face(selfId, tp->x, tp->y);
      const auto attack = blank.clone();
      attack.assign(Json{{"kind", "Attack"},
                         {"startedAt", when},
                         {"releaseAt", b->releaseAt / rate},
                         {"endsAt", b->releaseAt / rate},
                         {"target", b->target},
                         {"aim", pos(b->target)},
                         {"reach", f(base::max(0, reach))},
                         {"combo", c},
                         {"predicted", true}});
      h->startAction(selfId, attack);
      add("AttackWindup", -1,
          Json{{"attacker", selfId},
               {"target", b->target},
               {"targetPos", pos(b->target)},
               {"releaseAt", b->releaseAt / rate},
               {"combo", c},
               {"melee", melee},
               {"predicted", true}});
      return;
    }
    case MatchBeatTag::attackRelease: {
      const auto b = beatValue.as<MatchBeatAttackRelease>();
      const auto t = tracks.get(selfId);
      add("AttackRelease", -1,
          Json{{"attacker", selfId},
               {"target", b->target},
               {"from", pos(selfId)},
               {"to", pos(b->target)},
               {"impactAt", b->impactAt / rate},
               {"melee", b->melee},
               {"combo", t ? t->combo : 0},
               {"shot", b->melee ? -1 : b->shot},
               {"predicted", true}});
      return;
    }
    case MatchBeatTag::castStart: {
      const auto b = beatValue.as<MatchBeatCastStart>();
      const auto st = b->info->stages[base::min(b->stage, b->info->stages.length() - 1)];
      add("CastStart", -1,
          Json{{"caster", selfId},
               {"program", b->info->id},
               {"shape", SHAPE().get(base::str(CL_GET(st->shape, kind))).orElse("None")},
               {"aim", st->aim == StageInfoAim::enemy  ? "Enemy"
                       : st->aim == StageInfoAim::ally ? "Ally"
                       : st->aim == StageInfoAim::none ? "None"
                                                       : "Point"},
               {"target", b->target.orElse(-1)},
               {"from", v2(b->fromX, b->fromY)},
               {"to", v2(b->toX, b->toY)},
               {"releaseAt", b->releaseAt / rate},
               {"stage", b->stage + 1},
               {"ultimate", isUltimateProgram(b->info, m->slotOf(b->info->id), b->stage)},
               {"dashLength", f(dashLengthOf(st, b->fromX, b->fromY, b->toX, b->toY))},
               {"predicted", true}});
      return;
    }
    case MatchBeatTag::event: {
      break;
    }
  }
  const auto b = beatValue.as<MatchBeatEvent>();
  const auto event = b->ev;
  switch (CL_GET(event, type)) {
    case sim::ViewEventTag::damage: {
      const auto ev = event.as<sim::ViewEventDamage>();
      const auto target = m->lastPos.get(ev->target);
      const auto program = ev->program.orElse(base::none);
      const auto info = program.has() && !program->empty() ? m->infoOf(m->seatOf(ev->attacker), program) : base::none;
      const auto operative = m->isOperative(ev->target);
      const auto critical = ev->critical == true;
      // A basic attack's hit carries the attack it came from: the attacker's last one (game.ts, lastAttackVariant).
      const auto attack = ev->sourceKind == sim::SourceKind::basicAttack && ev->attacker.has() ? tracks.get(*ev->attacker) : base::none;
      add("Damage", ev->tick,
          Json{{"target", ev->target},
               {"attacker", ev->attacker.orElse(-1)},
               {"pos", pos(ev->target)},
               {"amount", f(ev->target == selfId ? b->shown : ev->amount)},
               {"absorbed", f(ev->absorbed.orElse(0))},
               {"combo", attack ? attack->combo : 0},
               {"melee", attack ? attack->melee : false},
               {"damageType", cap(base::str(ev->damageType))},
               {"sourceKind", SOURCE()[base::str(ev->sourceKind)]},
               {"program", program.orElse("")},
               {"critical", critical},
               {"ultimate",
                info != base::none &&
                    isUltimateProgram(*info, ev->attacker != base::none && m->seatOf(ev->attacker) == match->seat ? m->slotOf((*info)->id) : -1, 0)},
               {"shape", SHAPE().get(info ? base::str(CL_GET(info->shape, kind)) : "").orElse("None")},
               {"heavy", critical || (target != base::none && ev->amount >= target->maxIntegrity * 0.15)},
               {"priority", cap(base::str(hitPriority(selfId, ev->attacker, ev->target, operative)))},
               {"lethal", fr->view->events.some([&](sim::ViewEvent e) {
                  return e.is<sim::ViewEventDeath>() && e.as<sim::ViewEventDeath>()->entity == ev->target;
                }) || m->hidden.has(ev->target)}});
      return;
    }
    case sim::ViewEventTag::heal: {
      const auto ev = event.as<sim::ViewEventHeal>();
      add("Heal", ev->tick, Json{{"target", ev->target}, {"source", ev->source.orElse(-1)}, {"pos", pos(ev->target)}, {"amount", f(ev->amount)}});
      return;
    }
    case sim::ViewEventTag::attack: {
      const auto ev = event.as<sim::ViewEventAttack>();
      if (b->predicted) return;  // an own attack the prediction already showed
      const auto a = m->lastPos.get(ev->attacker);
      const auto t = ev->target.has() ? m->lastPos.get(*ev->target) : base::none;
      const auto reach = a && t ? base::inexact::hypot(t->x - a->x, t->y - a->y) - a->radius - t->radius : 0;
      const auto melee = a != base::none && t != base::none && reach <= MELEE_REACH;
      const auto c = h->combo(ev->attacker, when, melee);
      if (t) h->face(ev->attacker, t->x, t->y);
      const auto shot = ev->target.has() ? fr->others.find([&](base::Ref<MatchFrameOthers> o) {
        return o->state->e->kind == sim::EntityViewKind::projectile && o->state->e->sourceId == ev->attacker && o->state->e->targetId == ev->target;
      })
                                         : base::none;
      const auto attack = blank.clone();
      attack.assign(Json{{"kind", "Attack"},
                         {"startedAt", when},
                         {"releaseAt", when},
                         {"endsAt", when + 0.3},
                         {"target", ev->target.orElse(-1)},
                         {"aim", pos(ev->target)},
                         {"reach", f(base::max(0, reach))},
                         {"combo", c}});
      h->startAction(ev->attacker, attack);
      add("AttackRelease", ev->tick,
          Json{{"attacker", ev->attacker},
               {"target", ev->target.orElse(-1)},
               {"extraTargets", base::toJson(ev->extraTargets.orElse({}))},
               {"from", pos(ev->attacker)},
               {"to", pos(ev->target)},
               {"impactAt", when},
               {"melee", melee},
               {"combo", c},
               {"shot", shot ? shot->state->e->id : -1},
               {"predicted", false}});
      return;
    }
    case sim::ViewEventTag::attackArc: {
      const auto ev = event.as<sim::ViewEventAttackArc>();
      add("AttackArc", ev->tick,
          Json{{"attacker", ev->attacker.orElse(-1)}, {"targets", base::toJson(ev->targets)}, {"program", ev->program.orElse("")}});
      return;
    }
    case sim::ViewEventTag::cast: {
      const auto ev = event.as<sim::ViewEventCast>();
      if (b->predicted) return;  // an own cast the prediction shows already
      const auto info = m->infoOf(m->seatOf(ev->caster), ev->program);
      if (ev->caster != selfId) h->face(ev->caster, ev->x, ev->y);
      const auto casterPos = m->lastPos.get(ev->caster);
      const base::Null<base::Ref<StageInfo>> st = info ? info->stages[0] : base::Ref<StageInfo>{};
      const double fromX = casterPos ? casterPos->x : ev->x;
      const double fromY = casterPos ? casterPos->y : ev->y;
      add("CastStart", ev->tick,
          Json{{"caster", ev->caster},
               {"program", ev->program},
               {"shape", SHAPE().get(info ? base::str(CL_GET(info->shape, kind)) : "").orElse("None")},
               {"aim", cap(base::str(ev->aim))},
               {"target", ev->target.orElse(-1)},
               {"from", pos(ev->caster)},
               {"to", v2(ev->x, ev->y)},
               {"releaseAt", (ev->tick + ev->windup) / rate},
               {"stage", 1},
               {"ultimate", info != base::none && isUltimateProgram(*info, ev->caster == selfId ? m->slotOf((*info)->id) : -1, 0)},
               {"dashLength", f(dashLengthOf(st, fromX, fromY, ev->x, ev->y))},
               {"predicted", false}});
      return;
    }
    case sim::ViewEventTag::castEnded: {
      const auto ev = event.as<sim::ViewEventCastEnded>();
      add("CastEnded", ev->tick, Json{{"program", ev->program}, {"reason", ev->reason}});
      return;
    }
    case sim::ViewEventTag::death: {
      const auto ev = event.as<sim::ViewEventDeath>();
      const auto p = m->lastPos.get(ev->entity);
      if (ev->entity == selfId) return;  // told when the view said so (ownDown)
      fall(ev->entity, when, p && p->kind == "operative");
      add("Death", ev->tick,
          Json{{"entity", ev->entity},
               {"kind", p ? (KIND().get(p->kind).orElse("Drone")) : "Drone"},
               {"subtype", p ? p->subtype : ""},
               {"relation", p ? this->relation(p->team, ev->entity, selfId) : "Neutral"},
               {"pos", pos(ev->entity)}});
      return;
    }
    case sim::ViewEventTag::respawn: {
      const auto ev = event.as<sim::ViewEventRespawn>();
      if (ev->entity == selfId) return;  // told when the view brought it back (ownRespawn)
      fallen.del(ev->entity);
      add("Respawn", ev->tick, Json{{"entity", ev->entity}, {"pos", pos(ev->entity)}});
      return;
    }
    case sim::ViewEventTag::kill: {
      const auto ev = event.as<sim::ViewEventKill>();
      add("Kill", ev->tick, Json{{"victim", ev->victimSeat}, {"killer", ev->killerSeat}, {"assists", base::toJson(ev->assistSeats)}});
      return;
    }
    case sim::ViewEventTag::structure: {
      const auto ev = event.as<sim::ViewEventStructure>();
      const auto s = fr->view->structures.find([&](base::Ref<sim::StructureView> x) { return x->id == ev->structure; });
      add("StructureChanged", ev->tick,
          Json{{"structure", ev->structure},
               {"kind", s ? s->kind : ""},
               {"relation", s ? (s->team == match->team ? "Ally" : "Enemy") : "Neutral"},
               {"pos", s ? v2(s->x, s->y) : v2(0, 0)},
               {"change", cap(base::str(ev->change))}});
      return;
    }
    case sim::ViewEventTag::wave: {
      const auto ev = event.as<sim::ViewEventWave>();
      add("WaveLeft", ev->tick, Json{{"wave", ev->wave}});
      return;
    }
    case sim::ViewEventTag::pickup: {
      const auto ev = event.as<sim::ViewEventPickup>();
      add("PickupTaken", ev->tick,
          Json{{"entity", ev->entity}, {"buff", ev->buff}, {"pos", pos(ev->entity)}, {"lasts", (ev->ticks.orElse(0)) / rate}});
      return;
    }
    case sim::ViewEventTag::objective: {
      const auto ev = event.as<sim::ViewEventObjective>();
      const auto o = fr->view->objectives.find([&](base::Ref<sim::ObjectiveView> x) { return base::str(x->type) == base::str(ev->objective); });
      add("ObjectiveChanged", ev->tick,
          Json{{"objective", cap(base::str(ev->objective))},
               {"change", cap(base::str(ev->change))},
               {"hasTeam", ev->team != base::none},
               {"relation", ev->team == base::none    ? "Neutral"
                            : ev->team == match->team ? "Ally"
                                                      : "Enemy"},
               {"pos", o ? v2(o->x, o->y) : v2(0, 0)},
               {"lane", ev->lane.orElse("")}});
      return;
    }
    case sim::ViewEventTag::credits: {
      const auto ev = event.as<sim::ViewEventCredits>();
      add("Credits", ev->tick, Json{{"amount", f(ev->amount)}, {"reason", ev->reason}});
      return;
    }
    case sim::ViewEventTag::lastHit: {
      const auto ev = event.as<sim::ViewEventLastHit>();
      add("LastHit", ev->tick,
          Json{{"target", ev->target.orElse(-1)},
               {"pos", pos(ev->target)},
               {"neutral", ev->kind == sim::ViewEventLastHitKind::neutral},
               {"subtype", ev->subtype},
               {"denied", ev->denied},
               {"credits", f(droneLastHitReward(ev).orElse(ev->credits))}});
      return;
    }
    case sim::ViewEventTag::purchase: {
      const auto ev = event.as<sim::ViewEventPurchase>();
      add("Purchase", ev->tick, Json{{"cost", f(ev->cost)}, {"refund", f(ev->refund.orElse(0))}});
      return;
    }
    case sim::ViewEventTag::rejected: {
      const auto ev = event.as<sim::ViewEventRejected>();
      add("Rejected", ev->tick, Json{{"command", ev->command}, {"reason", ev->reason}});
      return;
    }
    case sim::ViewEventTag::matchEnd: {
      const auto ev = event.as<sim::ViewEventMatchEnd>();
      add("MatchEnded", ev->tick,
          Json{{"draw", ev->winner == sim::ViewEventMatchEndWinner::draw},
               {"winner", ev->winner == sim::ViewEventMatchEndWinner::draw  ? "Neutral"
                          : base::str(ev->winner) == base::str(match->team) ? "Ally"
                                                                            : "Enemy"}});
      return;
    }
    default:
      return;
  }
}
static Json predictedShot(double id, std::string subtype, sim::TeamName team, double x, double y, double dx, double dy, double target, double source,
                          std::string program, double presence) {
  return Json{{"id", id},           {"kind", "Projectile"}, {"subtype", subtype},      {"team", base::str(team)}, {"relation", "Self"},
              {"seat", -1},         {"lane", ""},           {"pos", v2(x, y)},         {"facing", v2(dx, dy)},    {"travel", v2(dx, dy)},
              {"speed", 0},         {"radius", 0},          {"presence", f(presence)}, {"predicted", true},       {"targetId", target},
              {"sourceId", source}, {"program", program}};
}
namespace frame {
static double approach(double current, double target, double seconds, double rate) {
  const auto step = rate * seconds;
  return current < target ? base::min(target, current + step) : base::max(target, current - step);
}
}  // namespace frame
static double channelSeconds(base::Ref<ProgramInfo> info) {
  const auto node = info->prog->nodes.get(0);
  const auto seconds = node ? node->p.get("seconds").orElse(base::Json{}) : base::Json{};
  return seconds.isNumber() ? seconds.asNumber() : 0;
}
constexpr double DEG_TO_RAD = 3.14159265358979323846 / 180.0;
static double shapeRange(base::Null<base::Ref<StageInfo>> st) {
  if (!st) return 0;
  if ((*st)->aim == StageInfoAim::enemy || (*st)->aim == StageInfoAim::ally) return (*st)->castRange;
  const auto& shape = (*st)->shape;
  switch (CL_GET(shape, kind)) {
    case CastShapeTag::line:
      return shape.as<CastShapeLine>()->length;
    case CastShapeTag::cone:
      return shape.as<CastShapeCone>()->range;
    case CastShapeTag::circle:
      return shape.as<CastShapeCircle>()->range;
    case CastShapeTag::nova:
      return shape.as<CastShapeNova>()->radius;
    case CastShapeTag::target:
      return shape.as<CastShapeTarget>()->range;
    case CastShapeTag::move:
      return shape.as<CastShapeMove>()->distance;
    case CastShapeTag::self:
      return 0;
  }
  return 0;
}
static double shapeLength(base::Null<base::Ref<StageInfo>> st) {
  if (!st) return 0;
  const auto& shape = (*st)->shape;
  if (const auto line = shape.tryAs<CastShapeLine>()) return line->length;
  if (const auto move = shape.tryAs<CastShapeMove>()) return move->distance;
  return 0;
}
static double shapeWidth(base::Null<base::Ref<StageInfo>> st) {
  if (!st) return 0;
  if (const auto line = (*st)->shape.tryAs<CastShapeLine>()) return line->width;
  return 0;
}
static double shapeAngleRadians(base::Null<base::Ref<StageInfo>> st) {
  if (!st) return 0;
  if (const auto cone = (*st)->shape.tryAs<CastShapeCone>()) return cone->angle * DEG_TO_RAD;
  return 0;
}
static double shapeRadius(base::Null<base::Ref<StageInfo>> st) {
  if (!st) return 0;
  const auto& shape = (*st)->shape;
  if (const auto circle = shape.tryAs<CastShapeCircle>()) return circle->radius;
  if (const auto nova = shape.tryAs<CastShapeNova>()) return nova->radius;
  return 0;
}
static bool shapeBlink(base::Null<base::Ref<StageInfo>> st) {
  if (!st) return false;
  if (const auto move = (*st)->shape.tryAs<CastShapeMove>()) return move->blink;
  return false;
}
static std::string aimShapeName(base::Null<base::Ref<StageInfo>> st) {
  if (!st) return "None";
  if ((*st)->aim == StageInfoAim::enemy || (*st)->aim == StageInfoAim::ally) return "Target";
  return SHAPE().get(base::str(CL_GET((*st)->shape, kind))).orElse("None");
}
static double dashLengthOf(base::Null<base::Ref<StageInfo>> st, double fromX, double fromY, double toX, double toY) {
  if (!st) return 0;
  if (const auto move = (*st)->shape.tryAs<CastShapeMove>()) {
    const double d0 = base::inexact::hypot(toX - fromX, toY - fromY);
    return base::min(move->distance, base::max(d0, 1.0));
  }
  return 0;
}
static bool isUltimateProgram(base::Ref<ProgramInfo> info, double slot, double stage) {
  if (info->recall) return false;
  const auto st = info->stages[base::max(0, base::min(stage, info->stages.length() - 1))];
  return slot == 3 || info->id == "pulse" || info->id == "timestop" || info->id == "refresh" || CL_GET(st->shape, kind) == CastShapeTag::nova;
}
static Json programLookJson(base::Ref<ProgramInfo> info, double owner, double slot, double stage) {
  const auto st = info->stages[base::max(0, base::min(stage, info->stages.length() - 1))];
  const bool harmless = info->look == DamageLook::none;
  const std::string look = info->look == DamageLook::tech ? "Tech" : info->look == DamageLook::override ? "Override" : "Kinetic";
  const bool hasShield = info->prog->nodes.some([](base::Ref<sim::CNode> n) { return n->block == "def.shield" || n->block == "def.spell_shield"; });
  const bool hasHeal = info->prog->nodes.some([](base::Ref<sim::CNode> n) { return n->block == "def.heal" || n->block == "def.hot"; });
  return Json{{"id", info->id},
              {"owner", owner},
              {"name", info->name},
              {"icon", ""},
              {"shape", SHAPE().get(base::str(CL_GET(st->shape, kind))).orElse("None")},
              {"range", f(shapeRange(st))},
              {"length", f(shapeLength(st))},
              {"width", f(shapeWidth(st))},
              {"angle", f(shapeAngleRadians(st))},
              {"radius", f(shapeRadius(st))},
              {"look", look},
              {"harmless", harmless},
              {"ultimate", isUltimateProgram(info, slot, stage)},
              {"blink", shapeBlink(st)},
              {"hasShield", hasShield},
              {"hasHeal", hasHeal},
              {"stages", info->stages.length()},
              {"castSeconds", f(info->castSeconds)}};
}
static double buffLeft(base::Ref<Match> m, std::string name, double ticksLeft) {
  const auto table = base::toJson(m->match->balance->objectives)["buffSeconds"];
  const auto total = table.isNullish() ? base::Json{} : table[name];
  return total.isNumber() && total.asNumber() > 0 ? base::min(1, ticksLeft / (total.asNumber() * m->match->tickRate)) : 1;
}
}  // namespace cl::client
