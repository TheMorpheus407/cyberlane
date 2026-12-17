// Dodging. The bot steps out of everything it can see coming and that geometry lets it leave: travelling shots,
// areas that are being wound up, telegraphed ground hits, and hostile zones. It reads only its own view: shots
// are entities with a velocity, wind-ups are part of the caster with their aim point, and what a Program does is
// in the caster's public build.
//
// This is the reference opponent of the price function: P(E) prices a delivery by the share of it that such a
// player cannot leave in time (docs/architecture.md, section 6).
#include "bots/dodge.h"

#include <tuple>

#include "bots/analyse.h"
#include "bots/brain.h"
#include "sim/content/data.h"
#include "sim/programs/types.h"
#include "sim/systems/commands.h"
#include "sim/view/types.h"

namespace cl::bots {

namespace {
struct Threat;
struct CastLevelResult;
}  // namespace

static bool walkable(base::Ref<sim::MapData> map, double x, double y, double clearance);
static base::Null<base::Ref<Threat>> corridor(base::Ref<Brain> b, base::Ref<sim::PlayerView> view, double ox, double oy, double ux, double uy,
                                              double length, double half, double eta);
static base::Null<base::Ref<Threat>> circle(base::Ref<Brain> b, base::Ref<sim::PlayerView> view, double cx, double cy, double radius, double eta);
static double sine(double deg);
static double num(base::Json n, std::string key, double fallback);
static base::Array<base::Ref<CastLevelResult>> castLevel(base::Ref<sim::ProgramDef> def);
static bool hostile(base::Json n);
static bool worthLeaving(base::Ref<Brain> b, base::Ref<sim::PlayerView> view, base::Null<double> sourceId, base::Null<std::string> program,
                         std::string block, double share);
static bool touchesOperatives(base::Json n);

/** Metres the bot wants between its edge and the edge of a threat. */
constexpr double MARGIN = 0.35;

namespace {
struct Threat {
  /** Seconds until it lands; the most urgent one is answered. */
  double eta;
  /** Where to go to be safe. */
  double x;
  double y;
};
CL_FIELDS(Threat, eta, x, y);

using Node = base::Json;
}  // namespace

static bool walkable(base::Ref<sim::MapData> map, double x, double y, double clearance) {
  for (const auto& s : map->walkable) {
    double dx = base::NaN;
    double dy = base::NaN;
    if (const auto sDisc = s.tryAs<sim::DiscShape>()) {
      dx = x - sDisc->x;
      dy = y - sDisc->y;
    } else {
      const auto sCapsule = s.as<sim::CapsuleShape>();
      const double vx = sCapsule->bx - sCapsule->ax;
      const double vy = sCapsule->by - sCapsule->ay;
      const double len2 = vx * vx + vy * vy;
      double t = len2 > 0 ? ((x - sCapsule->ax) * vx + (y - sCapsule->ay) * vy) / len2 : 0;
      t = base::max(0, base::min(1, t));
      dx = x - (sCapsule->ax + vx * t);
      dy = y - (sCapsule->ay + vy * t);
    }
    const double r = CL_GET(s, r) - clearance;
    if (r > 0 && dx * dx + dy * dy <= r * r) return true;
  }
  return false;
}

/**
 * A corridor from (ox, oy) along the unit vector (ux, uy), `length` long and `half` wide to each side. If the
 * bot stands in it, the way out is sideways, on the side it is already on, or the other one if that is a wall.
 */
static base::Null<base::Ref<Threat>> corridor(base::Ref<Brain> b, base::Ref<sim::PlayerView> view, double ox, double oy, double ux, double uy,
                                              double length, double half, double eta) {
  const auto me = view->self;
  const double rx = me->x - ox;
  const double ry = me->y - oy;
  const double along = rx * ux + ry * uy;
  const double across = rx * -uy + ry * ux;
  const double reach = half + me->radius + MARGIN;
  if (along < -me->radius - MARGIN || along > length + me->radius + MARGIN || base::abs(across) >= reach) return base::none;
  const double side = across >= 0 ? 1 : -1;
  for (const auto& s : base::Array<double>{side, -side}) {
    const double need = s == side ? reach - base::abs(across) : reach + base::abs(across);
    const double x = me->x + -uy * s * (need + 0.3);
    const double y = me->y + ux * s * (need + 0.3);
    if (walkable(b->init->map, x, y, me->radius)) return base::make<Threat>({.eta = eta, .x = x, .y = y});
  }
  return base::none;
}

/** A circle at (cx, cy). If the bot stands in it, the way out is straight away from the centre. */
static base::Null<base::Ref<Threat>> circle(base::Ref<Brain> b, base::Ref<sim::PlayerView> view, double cx, double cy, double radius, double eta) {
  const auto me = view->self;
  const double dx = me->x - cx;
  const double dy = me->y - cy;
  const double d = base::sqrt(dx * dx + dy * dy);
  const double reach = radius + me->radius + MARGIN;
  if (d >= reach) return base::none;
  // From the exact centre every direction is as good; toward the own spawn is the safe one.
  double ux = d > 1e-6 ? dx / d : b->spawn->x - me->x;
  double uy = d > 1e-6 ? dy / d : b->spawn->y - me->y;
  const double len = base::sqrt(ux * ux + uy * uy);
  if (len < 1e-6) return base::none;
  ux /= len;
  uy /= len;
  const double need = reach - d + 0.3;
  // Straight out, or along the best of a few directions if a wall is there.
  const base::Array<std::tuple<double, double>> tries = {
      {ux, uy},
      {-uy, ux},
      {uy, -ux},
      {-ux, -uy},
  };
  for (const auto& [tx, ty] : tries) {
    const double out = tx == ux && ty == uy ? need : reach + d + 0.3;
    const double x = me->x + tx * out;
    const double y = me->y + ty * out;
    if (walkable(b->init->map, x, y, me->radius)) return base::make<Threat>({.eta = eta, .x = x, .y = y});
  }
  return base::none;
}

/** Sine of an angle between 0 and 180 degrees (Bhaskara's approximation, good to 0.2 %; no engine trigonometry). */
static double sine(double deg) {
  const double p = deg * (180 - deg);
  return (4 * p) / (40500 - p);
}

static double num(base::Json n, std::string key, double fallback) {
  const auto v = n[key];
  return v.isNumber() ? v.asNumber() : fallback;
}

namespace {
struct CastLevelResult {
  Node node;
  double delay;
};
CL_FIELDS(CastLevelResult, node, delay);
}  // namespace

/** The deliveries a cast sets off at once: the children of its activation (delays one level down included). */
static base::Array<base::Ref<CastLevelResult>> castLevel(base::Ref<sim::ProgramDef> def) {
  const base::Array<base::Ref<CastLevelResult>> out;
  const Node root = def->root;
  base::Fn<void(base::Json, double)> visit;
  visit = [&](base::Json list, double delay) {
    if (!list.isArray()) return;
    for (const auto& raw : list.asArray()) {
      if (raw["block"] == "del.delay")
        visit(raw["then"], delay + num(raw, "seconds", 0));
      else
        out.push(base::make<CastLevelResult>({.node = raw, .delay = delay}));
    }
  };
  visit(root["do"], 0);
  return out;
}

static bool hostile(base::Json n) {
  return n["side"] != "ally";
}

/** Share of the bot's current Integrity that a zone has to threaten before the bot gives up its place for it. */
constexpr double ZONE_WORTH = 0.1;
/** The same for a shot or a wind-up, which one step aside answers: much less is enough. */
constexpr double SHOT_WORTH = 0.03;

/**
 * Whether a zone is worth walking out of: it holds or stuns, or the damage of staying through its next pulses is
 * a tenth of what the bot has left. What the zone does is read from its owner's public build; a zone whose
 * owner is not in sight is left, because nothing is known about it.
 */
static bool worthLeaving(base::Ref<Brain> b, base::Ref<sim::PlayerView> view, base::Null<double> sourceId, base::Null<std::string> program,
                         std::string block, double share = ZONE_WORTH) {
  if (sourceId == base::none || program == base::none) return true;
  const auto owner = view->entities.find([&](base::Ref<sim::EntityView> e) { return e->id == *sourceId; });
  const auto info = owner ? view->players.find([&](base::Ref<sim::PlayerInfo> p) { return p->seat == owner->seat; }) : base::none;
  const auto def = info ? info->build->programs.find([&](base::Ref<sim::ProgramDef> p) { return p->id == *program; }) : base::none;
  if (!info || !def) return true;
  double levels = 0;
  for (const auto& id : info->build->augments.keys()) levels += info->build->augments[id];
  const std::string key = base::cat(info->seat, ":", *program, ":", levels, ":", block);
  auto known = b->zoneThreat.get(key);
  if (!known) {
    const auto compiled = b->preview->validate(base::toJson(*def))->program;
    if (!compiled) return true;
    const auto aug = b->init->balance->augments;
    const auto lv = [&](std::string id) {
      return info->build->augments.get(id).orElse(0) * (aug.has(id) ? aug[id]->perLevel : 0);
    };
    const auto play = analyse(*compiled, base::make<OwnerStats>({.weaponPower = b->init->balance->operative->attack->damage + lv("weapon"),
                                                                 .compute = lv("compute"),
                                                                 .maxIntegrity = b->init->balance->operative->integrity + lv("integrity")}));
    // The zone or the shot is the Program's block of that kind: what it cannot touch, it does not threaten.
    const auto carriers =
        compiled->nodes.filter([&](base::Ref<sim::CNode> n) { return n->block == block && n->p.get("side").orElse(base::Json{}) != "ally"; });
    bool operatives = carriers.length() == 0 || carriers.some([&](base::Ref<sim::CNode> n) { return touchesOperatives(n->p); });
    if (operatives && block == "del.circle") {
      // An announced ground hit that only places a zone threatens whom the zone touches.
      const auto zones =
          compiled->nodes.filter([&](base::Ref<sim::CNode> n) { return n->block == "wld.zone" && n->p.get("side").orElse(base::Json{}) != "ally"; });
      const bool direct =
          carriers.some([&](base::Ref<sim::CNode> n) { return touchesOperatives(n->p) && n->kids.get("effects").orElse({}).length() > 0; });
      if (!direct && zones.length() > 0) operatives = zones.some([&](base::Ref<sim::CNode> n) { return touchesOperatives(n->p); });
    }
    known = base::make<BrainZoneThreat>({.damage = play->damage, .holds = play->stun > 0 || play->root > 0, .operatives = operatives});
    b->zoneThreat.set(key, *known);
  }
  // A zone or a shot that does not touch Operatives (a wave clear, say) is no threat to this one.
  if (!known->operatives) return false;
  if (b->dodgeAll) return true;
  return known->holds || known->damage >= share * view->self->integrity;
}

/** True if a delivery's classes include Operatives (a definition from a view has its defaults filled in). */
static bool touchesOperatives(base::Json n) {
  const auto a = n["affects"];
  return !a.isArray() || a.asArray().indexOf("operative") >= 0;
}

/**
 * The move that takes the bot out of the most urgent threat it stands in, or null if it stands in none (or in
 * one it cannot leave).
 */
base::Null<sim::Command> dodgeCommand(base::Ref<Brain> b, base::Ref<sim::PlayerView> view) {
  const auto me = view->self;
  if (!me->alive || me->disabled || me->rooted || me->casting != base::none) return base::none;
  const double hz = b->init->tickRate;
  const base::Array<base::Ref<Threat>> threats;
  const auto add = [&](base::Null<base::Ref<Threat>> t) {
    if (t) threats.push(*t);
  };
  // Shots in flight.
  for (const auto& e : view->entities) {
    if (e->kind != sim::EntityViewKind::projectile || e->subtype != "program" || base::str(e->team) == base::str(b->init->team)) continue;
    if (!worthLeaving(b, view, e->sourceId, e->program, "del.line", SHOT_WORTH)) continue;
    const double speed = base::sqrt(e->vx * e->vx + e->vy * e->vy);
    if (speed < 1e-6) continue;
    const double ux = e->vx / speed;
    const double uy = e->vy / speed;
    const double along = (me->x - e->x) * ux + (me->y - e->y) * uy;
    add(corridor(b, view, e->x, e->y, ux, uy, e->rangeLeft, e->radius, base::max(0, along) / speed));
  }
  // Ground hits that are announced, and zones that are there.
  for (const auto& z : view->zones) {
    if (base::str(z->team) == base::str(b->init->team) || z->kind == sim::ZoneViewKind::trap) continue;
    // A zone that is already there is left only if staying costs more than leaving: a bot that walks out of
    // every weak zone can be kept from its lane for a few points of damage (the league's search found exactly
    // that). Telegraphs are single hits and cost one step, so they are always left.
    if (!worthLeaving(b, view, z->sourceId, z->program, z->kind == sim::ZoneViewKind::telegraph ? "del.circle" : "wld.zone")) continue;
    add(circle(b, view, z->x, z->y, z->radius, z->kind == sim::ZoneViewKind::telegraph ? z->ticksLeft.orElse(0) / hz : 0));
  }
  // Wind-ups of enemies in sight: what will come is in their public build.
  for (const auto& e : view->entities) {
    if (e->kind != sim::EntityViewKind::operative || base::str(e->team) == base::str(b->init->team) || e->casting == base::none ||
        e->casting->kind != sim::CastingViewKind::windup)
      continue;
    const auto info = view->players.find([&](base::Ref<sim::PlayerInfo> p) { return p->seat == e->seat; });
    const auto def = info ? info->build->programs.find([&](base::Ref<sim::ProgramDef> p) { return p->id == e->casting->program; }) : base::none;
    if (def && !worthLeaving(b, view, e->id, def->id, "", SHOT_WORTH)) continue;
    if (!def) continue;
    const double left = e->casting->ticksLeft / hz;
    const auto ax = e->casting->x;
    const auto ay = e->casting->y;
    for (const auto& castLevelResult : castLevel(*def)) {
      const Node node = castLevelResult->node;
      const double delay = castLevelResult->delay;
      if (!hostile(node) || !touchesOperatives(node)) continue;
      const double eta = left + delay;
      if (node["block"] == "del.nova") {
        add(circle(b, view, e->x, e->y, num(node, "radius", 0), eta));
        continue;
      }
      if (ax == base::none || ay == base::none) continue;
      const double dx = *ax - e->x;
      const double dy = *ay - e->y;
      const double d = base::sqrt(dx * dx + dy * dy);
      if (node["block"] == "del.circle") {
        const double range = num(node, "range", 0);
        const double f = d > range && d > 1e-6 ? range / d : 1;
        add(circle(b, view, e->x + dx * f, e->y + dy * f, num(node, "radius", 0), eta + num(node, "delay", 0)));
        continue;
      }
      if (d < 1e-6) continue;
      const double ux = dx / d;
      const double uy = dy / d;
      if (node["block"] == "del.line") {
        const double along = (me->x - e->x) * ux + (me->y - e->y) * uy;
        add(corridor(b, view, e->x, e->y, ux, uy, num(node, "range", 0), num(node, "width", 0) / 2,
                     eta + base::max(0, along) / num(node, "speed", 20)));
      } else if (node["block"] == "del.line_area") {
        add(corridor(b, view, e->x, e->y, ux, uy, num(node, "range", 0), num(node, "width", 0) / 2, eta));
      } else if (node["block"] == "del.cone") {
        // Leaving a cone sideways means leaving the strip as wide as the cone is at the bot's distance.
        const double range = num(node, "range", 0);
        const double along = (me->x - e->x) * ux + (me->y - e->y) * uy;
        if (along > 0 && along <= range + me->radius) {
          const double across = base::abs((me->x - e->x) * -uy + (me->y - e->y) * ux);
          const double half = num(node, "angle", 60) / 2;
          // Half-width of the cone at the bot's distance: along x tan(half angle).
          const double tan = half >= 85 ? 12 : sine(half) / sine(90 - half);
          if (across <= along * tan + me->radius) add(corridor(b, view, e->x, e->y, ux, uy, range, along * tan, eta));
        }
      }
    }
  }
  if (threats.length() == 0) return base::none;
  auto best = threats[0];
  for (const auto& t : threats)
    if (t->eta < best->eta) best = t;
  return base::make<sim::CommandMove>({.x = best->x, .y = best->y});
}

}  // namespace cl::bots
