// Wave 4 Condition blocks: cnd.target_status, cnd.facing, cnd.isolation, cnd.line_of_sight, cnd.distance, cnd.terrain.
// All six evaluate synchronously at resolution time and branch into `then` or `else`.
#include "sim/programs/blocks/conditions.h"

#include "sim/context.h"
#include "sim/programs/api.h"
#include "sim/programs/blocks/common.h"
#include "sim/programs/types.h"
#include "sim/types.h"
#include "sim/world/grid.h"

namespace cl::sim {

static base::Record<base::Ref<SlotSpec>> BRANCH_SLOTS();
static base::Set<std::string> HOSTILE_STATUS();
static base::Set<std::string> CC_LIVE_KINDS();
static bool hasStatusKind(base::Ref<Rt> rt, base::Ref<Entity> t, std::string kind);
static bool hasLiveCc(base::Ref<Rt> rt, base::Ref<Entity> t);
static bool hasAnyDebuff(base::Ref<Rt> rt, base::Ref<Entity> t);
static base::Record<double> STATUS_WEIGHT();
static base::Record<double> FACING_WEIGHT();

static base::Record<base::Ref<SlotSpec>> BRANCH_SLOTS() {
  static thread_local const base::Record<base::Ref<SlotSpec>> value = {
      {"then", base::make<SlotSpec>({.accepts = {Category::delivery, Category::action, Category::effect, Category::condition},
                                     .many = true,
                                     .target = SlotSpecTarget::inherit,
                                     .doc = "runs if the condition holds"})},
      {"else", base::make<SlotSpec>({.accepts = {Category::delivery, Category::action, Category::effect, Category::condition},
                                     .many = true,
                                     .target = SlotSpecTarget::inherit,
                                     .doc = "runs if the condition does not hold"})},
  };
  return value;
}

static base::Set<std::string> HOSTILE_STATUS() {
  static thread_local const base::Set<std::string> value = {"slow",   "debuff",         "dot",       "tether", "echo", "stick",
                                                            "reveal", "heal_reduction", "vulnerable"};
  return value;
}

static base::Set<std::string> CC_LIVE_KINDS() {
  static thread_local const base::Set<std::string> value = {
      "slow",   "stun",  "root",     "airborne", "silence", "taunt",     "fear",  "charm",     "blind",
      "disarm", "sleep", "suppress", "ground",   "tether",  "polymorph", "break", "time_stop",
  };
  return value;
}

static bool hasStatusKind(base::Ref<Rt> rt, base::Ref<Entity> t, std::string kind) {
  const auto list = rt->world->statuses;
  for (double i = 0; i < list.length(); i++) {
    const auto s = list[i];
    if (s->targetId == t->id && base::str(s->kind) == kind && rt->world->tick < s->until) return true;
  }
  return false;
}

static bool hasLiveCc(base::Ref<Rt> rt, base::Ref<Entity> t) {
  if (base::bitAnd(t->cc, base::bitNot(CC_VULNERABLE)) != 0) return true;
  const auto list = rt->world->statuses;
  for (double i = 0; i < list.length(); i++) {
    const auto s = list[i];
    if (s->targetId == t->id && rt->world->tick < s->until && CC_LIVE_KINDS().has(base::str(s->kind))) return true;
  }
  return false;
}

static bool hasAnyDebuff(base::Ref<Rt> rt, base::Ref<Entity> t) {
  if (t->cc != 0 || t->healCut > 0) return true;
  const auto list = rt->world->statuses;
  for (double i = 0; i < list.length(); i++) {
    const auto s = list[i];
    if (s->targetId == t->id && rt->world->tick < s->until && (HOSTILE_STATUS().has(base::str(s->kind)) || CC_LIVE_KINDS().has(base::str(s->kind))))
      return true;
  }
  return false;
}

static base::Record<double> STATUS_WEIGHT() {
  static thread_local const base::Record<double> value = {
      {"any_debuff", 1.2},      {"cc", 1.0},   {"slow", 0.9},   {"dot", 0.85}, {"root", 0.75}, {"vulnerable", 0.75},
      {"heal_reduction", 0.75}, {"stun", 0.7}, {"shield", 0.65}};
  return value;
}

base::Ref<BlockSpec> cndTargetStatus() {
  static thread_local const auto value = base::make<BlockSpec>({
      .id = "cnd.target_status",
      .axis = "cnd",
      .tier = 2,
      .category = Category::condition,
      .status = BlockStatus::done,
      .summary = "Runs `then` if the target currently carries the named status category, else `else`.",
      .note = "Counterplay: cleanse or wait out the status before engaging. Checks live flags and statuses at resolution time.",
      .params =
          {
              {"status",
               base::make<ParamSpecEnum>({.values = {"cc", "slow", "stun", "root", "dot", "shield", "vulnerable", "heal_reduction", "any_debuff"},
                                          .def = "cc",
                                          .doc = "Status category to test on the target."})},
          },
      .slots = BRANCH_SLOTS(),
      .check =
          [=](base::Ref<CNode> n, base::Array<base::Ref<CNode>> /*nodes*/, base::Fn<void(std::string message)> err) {
            if (!n->hasUnit) err("cnd.target_status needs a target unit; put it inside a delivery or trigger");
            if (n->kids["then"].length() + n->kids["else"].length() == 0) err("a condition needs something in then or else");
          },
      .resolve =
          [=](base::Ref<Rt> rt, base::Ref<CNode> n, base::Ref<FxCtx> c, base::Ref<Exec> x) {
            const auto t = liveUnit(rt, c->targetId);
            if (!t) return;
            const std::string st = n->p["status"].asString();
            bool holds = false;
            if (st == "cc")
              holds = hasLiveCc(rt, *t);
            else if (st == "slow")
              holds = hasStatusKind(rt, *t, "slow") || t->speed < t->baseSpeed - 1e-6;
            else if (st == "stun")
              holds = base::bitAnd(t->cc, CC_STUN) != 0 || hasStatusKind(rt, *t, "stun") || hasStatusKind(rt, *t, "time_stop");
            else if (st == "root")
              holds = base::bitAnd(t->cc, CC_ROOT) != 0 || hasStatusKind(rt, *t, "root");
            else if (st == "dot")
              holds = hasStatusKind(rt, *t, "dot");
            else if (st == "shield")
              holds = t->shield > 0 || hasStatusKind(rt, *t, "shield");
            else if (st == "vulnerable")
              holds = base::bitAnd(t->cc, CC_VULNERABLE) != 0 || hasStatusKind(rt, *t, "vulnerable");
            else if (st == "heal_reduction")
              holds = t->healCut > 0 || hasStatusKind(rt, *t, "heal_reduction");
            else
              holds = hasAnyDebuff(rt, *t);
            run(rt, x, n, holds ? "then" : "else", c);
          },
      .price =
          [=](base::Ref<Pricer> pr, base::Ref<CNode> n, base::Ref<PriceEnv> env) {
            const std::string st = n->p["status"].asString();
            const double w = STATUS_WEIGHT().get(st).orElse(1);
            const auto p = base::min(0.9, pr->k("cndStatusShare") * w);
            const double thenPrice = pr->slot(n, "then", branchEnv(pr, env, p, base::cat("cnd.target_status:", st, ":then")));
            return thenPrice + pr->slot(n, "else", branchEnv(pr, env, 1 - p, base::cat("cnd.target_status:", st, ":else")));
          },
  });
  return value;
}

static base::Record<double> FACING_WEIGHT() {
  static thread_local const base::Record<double> value = {{"behind", 0.45}, {"front", 0.55}, {"facing_caster", 0.4}};
  return value;
}

base::Ref<BlockSpec> cndFacing() {
  static thread_local const auto value = base::make<BlockSpec>({
      .id = "cnd.facing",
      .axis = "cnd",
      .tier = 2,
      .category = Category::condition,
      .status = BlockStatus::done,
      .summary = "Runs `then` when the target's facing matches `relation` relative to the caster/origin (`behind`, `front`, `facing_caster`), else "
                 "`else`.",
      .note = "Counterplay: turn toward a backstab attacker or turn away from a gaze effect. Units update facing on movement, attacks and casts.",
      .params =
          {
              {"relation", base::make<ParamSpecEnum>(
                               {.values = {"behind", "front", "facing_caster"}, .def = "behind", .doc = "Required orientation of the target."})},
          },
      .slots = BRANCH_SLOTS(),
      .check =
          [=](base::Ref<CNode> n, base::Array<base::Ref<CNode>> /*nodes*/, base::Fn<void(std::string message)> err) {
            if (!n->hasUnit) err("cnd.facing needs a target unit; put it inside a delivery or trigger");
            if (n->kids["then"].length() + n->kids["else"].length() == 0) err("a condition needs something in then or else");
          },
      .resolve =
          [=](base::Ref<Rt> rt, base::Ref<CNode> n, base::Ref<FxCtx> c, base::Ref<Exec> x) {
            const auto t = liveUnit(rt, c->targetId);
            if (!t) return;
            const auto o = ownerOf(rt, x);
            double vx = t->x - c->sx;
            double vy = t->y - c->sy;
            if (vx * vx + vy * vy < 1e-8) {
              vx = t->x - o->x;
              vy = t->y - o->y;
            }
            const auto d = base::sqrt(vx * vx + vy * vy);
            bool holds = false;
            if (d > 1e-6) {
              const double dot = (vx / d) * t->facingX + (vy / d) * t->facingY;
              const std::string rel = n->p["relation"].asString();
              // Vector caster->target aligns with target facing when attacking from behind (dot > 0).
              if (rel == "behind")
                holds = dot > 0.35;
              else if (rel == "front")
                holds = dot < -0.35;
              else
                holds = dot < -0.5;
            }
            run(rt, x, n, holds ? "then" : "else", c);
          },
      .price =
          [=](base::Ref<Pricer> pr, base::Ref<CNode> n, base::Ref<PriceEnv> env) {
            const std::string rel = n->p["relation"].asString();
            const auto p = base::min(0.85, pr->k("cndFacingShare") * (FACING_WEIGHT().get(rel).orElse(0.5)));
            const double thenPrice = pr->slot(n, "then", branchEnv(pr, env, p, base::cat("cnd.facing:", rel, ":then")));
            return thenPrice + pr->slot(n, "else", branchEnv(pr, env, 1 - p, base::cat("cnd.facing:", rel, ":else")));
          },
  });
  return value;
}

base::Ref<BlockSpec> cndIsolation() {
  static thread_local const auto value = base::make<BlockSpec>({
      .id = "cnd.isolation",
      .axis = "cnd",
      .tier = 2,
      .category = Category::condition,
      .status = BlockStatus::done,
      .summary = "Runs `then` when the target has no living allied Operative or Drone within `radius`, else `else`.",
      .note = "Counterplay: fight near allied Drones or teammates to break isolation.",
      .params =
          {
              {"radius", metres(2, 12, "Distance within which no ally of the target may stand.", 5)},
          },
      .slots = BRANCH_SLOTS(),
      .check =
          [=](base::Ref<CNode> n, base::Array<base::Ref<CNode>> /*nodes*/, base::Fn<void(std::string message)> err) {
            if (!n->hasUnit) err("cnd.isolation needs a target unit; put it inside a delivery or trigger");
            if (n->kids["then"].length() + n->kids["else"].length() == 0) err("a condition needs something in then or else");
          },
      .resolve =
          [=](base::Ref<Rt> rt, base::Ref<CNode> n, base::Ref<FxCtx> c, base::Ref<Exec> x) {
            const auto t = liveUnit(rt, c->targetId);
            if (!t) return;
            const auto near = unitsInCircle(rt, t->x, t->y, n->p["radius"].asNumber());
            bool isolated = true;
            for (double i = 0; i < near.length(); i++) {
              const auto u = near[i];
              if (u->id == t->id || u->team != t->team) continue;
              if (u->kind == EntityKind::operative || u->kind == EntityKind::drone) {
                isolated = false;
                break;
              }
            }
            run(rt, x, n, isolated ? "then" : "else", c);
          },
      .price =
          [=](base::Ref<Pricer> pr, base::Ref<CNode> n, base::Ref<PriceEnv> env) {
            const double r = n->p["radius"].asNumber();
            const double ref = pr->k("cndIsolationRef");
            // Smaller radius is easier to satisfy (cheaper counterplay), larger radius is harder.
            const auto p = base::min(0.9, ref / (r + ref));
            const double thenPrice = pr->slot(n, "then", branchEnv(pr, env, p, "cnd.isolation:then"));
            return thenPrice + pr->slot(n, "else", branchEnv(pr, env, 1 - p, "cnd.isolation:else"));
          },
  });
  return value;
}

base::Ref<BlockSpec> cndLineOfSight() {
  static thread_local const auto value = base::make<BlockSpec>({
      .id = "cnd.line_of_sight",
      .axis = "cnd",
      .tier = 2,
      .category = Category::condition,
      .status = BlockStatus::done,
      .summary = "Runs `then` if a straight line from the caster or origin to the target is clear of walls, else `else`.",
      .note = "Counterplay: break line of sight behind a wall. Units do not block line of sight (spec v3 section 7).",
      .params =
          {
              {"from",
               base::make<ParamSpecEnum>({.values = {"caster", "origin"}, .def = "caster", .doc = "Point from which line of sight is checked."})},
          },
      .slots = BRANCH_SLOTS(),
      .check =
          [=](base::Ref<CNode> n, base::Array<base::Ref<CNode>> /*nodes*/, base::Fn<void(std::string message)> err) {
            if (!n->hasUnit) err("cnd.line_of_sight needs a target unit; put it inside a delivery or trigger");
            if (n->kids["then"].length() + n->kids["else"].length() == 0) err("a condition needs something in then or else");
          },
      .resolve =
          [=](base::Ref<Rt> rt, base::Ref<CNode> n, base::Ref<FxCtx> c, base::Ref<Exec> x) {
            const auto t = liveUnit(rt, c->targetId);
            if (!t) return;
            const auto o = ownerOf(rt, x);
            const double ax = n->p.get("from").orElse(base::Json{}) == "origin" ? c->sx : o->x;
            const double ay = n->p.get("from").orElse(base::Json{}) == "origin" ? c->sy : o->y;
            const bool clear = lineClear(rt->ctx->grid, rt->ctx->grid->open, ax, ay, t->x, t->y);
            run(rt, x, n, clear ? "then" : "else", c);
          },
      .price =
          [=](base::Ref<Pricer> pr, base::Ref<CNode> n, base::Ref<PriceEnv> env) {
            const auto p = base::min(0.95, pr->k("cndLosShare"));
            const double thenPrice = pr->slot(n, "then", branchEnv(pr, env, p, "cnd.line_of_sight:then"));
            return thenPrice + pr->slot(n, "else", branchEnv(pr, env, 1 - p, "cnd.line_of_sight:else"));
          },
  });
  return value;
}

base::Ref<BlockSpec> cndDistance() {
  static thread_local const auto value = base::make<BlockSpec>({
      .id = "cnd.distance",
      .axis = "cnd",
      .tier = 2,
      .category = Category::condition,
      .status = BlockStatus::done,
      .summary = "Runs `then` if the target's distance from the caster or origin is below or above a threshold, else `else`.",
      .note = "Counterplay: close the gap against sweet-spot long-range bonuses or kite out of point-blank bonuses.",
      .params =
          {
              {"from",
               base::make<ParamSpecEnum>({.values = {"caster", "origin"}, .def = "caster", .doc = "Reference point for the distance check."})},
              {"below",
               base::make<ParamSpecNumber>({.min = 1, .max = 30, .optional = true, .unit = "m", .doc = "True if distance is at or below this."})},
              {"above",
               base::make<ParamSpecNumber>({.min = 1, .max = 30, .optional = true, .unit = "m", .doc = "True if distance is at or above this."})},
          },
      .slots = BRANCH_SLOTS(),
      .check =
          [=](base::Ref<CNode> n, base::Array<base::Ref<CNode>> /*nodes*/, base::Fn<void(std::string message)> err) {
            if (n->p.get("below").orElse(base::Json{}).isUndefined() == n->p.get("above").orElse(base::Json{}).isUndefined())
              err(R"(give exactly one of "below" and "above")");
            if (!n->hasUnit) err("cnd.distance needs a target unit; put it inside a delivery or trigger");
            if (n->kids["then"].length() + n->kids["else"].length() == 0) err("a condition needs something in then or else");
          },
      .resolve =
          [=](base::Ref<Rt> rt, base::Ref<CNode> n, base::Ref<FxCtx> c, base::Ref<Exec> x) {
            const auto t = liveUnit(rt, c->targetId);
            if (!t) return;
            const auto o = ownerOf(rt, x);
            const double ax = n->p.get("from").orElse(base::Json{}) == "origin" ? c->sx : o->x;
            const double ay = n->p.get("from").orElse(base::Json{}) == "origin" ? c->sy : o->y;
            const auto d = base::sqrt((t->x - ax) * (t->x - ax) + (t->y - ay) * (t->y - ay));
            const bool holds =
                !n->p.get("below").orElse(base::Json{}).isUndefined() ? d <= (n->p["below"].asNumber()) : d >= (n->p["above"].asNumber());
            run(rt, x, n, holds ? "then" : "else", c);
          },
      .price =
          [=](base::Ref<Pricer> pr, base::Ref<CNode> n, base::Ref<PriceEnv> env) {
            const double ref = pr->k("cndDistanceRef");
            const double floor = pr->k("conditionFloor");
            double pThen = base::NaN;
            double pElse = base::NaN;
            std::string key;
            if (!n->p.get("below").orElse(base::Json{}).isUndefined()) {
              const double below = n->p["below"].asNumber();
              // Anti-tautology: inside a delivery whose max range is <= below, distance <= below always holds.
              pThen = below >= env->maxRange ? 1 : floor + (1 - floor) * (below / (below + ref * 0.5));
              pElse = base::max(floor, 1 - pThen);
              key = base::cat("cnd.distance:", n->p.get("from").orElse(base::Json{}), ":below");
            } else {
              const double above = n->p["above"].asNumber();
              pThen = floor + (1 - floor) * (ref / (above + ref));
              // Anti-tautology: inside a delivery whose max range is < above, the else branch always holds.
              pElse = above > env->maxRange ? 1 : base::max(floor, 1 - pThen);
              key = base::cat("cnd.distance:", n->p.get("from").orElse(base::Json{}), ":above");
            }
            const double thenPrice = pr->slot(n, "then", branchEnv(pr, env, pThen, base::cat(key, ":then")));
            return thenPrice + pr->slot(n, "else", branchEnv(pr, env, pElse, base::cat(key, ":else")));
          },
  });
  return value;
}

base::Ref<BlockSpec> cndTerrain() {
  static thread_local const auto value = base::make<BlockSpec>({
      .id = "cnd.terrain",
      .axis = "cnd",
      .tier = 2,
      .category = Category::condition,
      .status = BlockStatus::done,
      .summary = "Runs `then` if the target or owner stands inside cover or within `radius` of a wall, else `else`.",
      .note = "Counterplay: fight in open lanes away from walls or step out of cover.",
      .params =
          {
              {"who", base::make<ParamSpecEnum>({.values = {"target", "self"}, .def = "target", .doc = "Whose position is tested."})},
              {"near", base::make<ParamSpecEnum>({.values = {"wall", "cover"}, .def = "wall", .doc = "Terrain feature to test for."})},
              {"radius", metres(0.5, 4, "Search radius around the unit when testing near a wall.", 1.5)},
          },
      .slots = BRANCH_SLOTS(),
      .check =
          [=](base::Ref<CNode> n, base::Array<base::Ref<CNode>> /*nodes*/, base::Fn<void(std::string message)> err) {
            if (n->p.get("who").orElse(base::Json{}) == "target" && !n->hasUnit)
              err(R"("who: target" needs a unit; put cnd.terrain inside a delivery or trigger, or use "who: self")");
            if (n->kids["then"].length() + n->kids["else"].length() == 0) err("a condition needs something in then or else");
          },
      .resolve =
          [=](base::Ref<Rt> rt, base::Ref<CNode> n, base::Ref<FxCtx> c, base::Ref<Exec> x) {
            const auto u = n->p.get("who").orElse(base::Json{}) == "self" ? ownerOf(rt, x) : liveUnit(rt, c->targetId);
            if (!u || !u->alive) return;
            bool holds = false;
            if (n->p.get("near").orElse(base::Json{}) == "cover") {
              holds = u->coverId >= 0;
            } else {
              const auto g = rt->ctx->grid;
              const double r = (n->p["radius"].asNumber()) + u->radius;
              const double r2 = r * r;
              const auto cx0 = base::max(0, base::floor((u->x - r) / g->cell));
              const auto cx1 = base::min(g->cols - 1, base::floor((u->x + r) / g->cell));
              const auto cy0 = base::max(0, base::floor((u->y - r) / g->cell));
              const auto cy1 = base::min(g->rows - 1, base::floor((u->y + r) / g->cell));
              for (double cy = cy0; cy <= cy1; cy++) {
                for (double cx = cx0; cx <= cx1; cx++) {
                  if (g->open[cy * g->cols + cx] == 1) continue;
                  const auto nx = base::max(cx * g->cell, base::min((cx + 1) * g->cell, u->x));
                  const auto ny = base::max(cy * g->cell, base::min((cy + 1) * g->cell, u->y));
                  const double dx = u->x - nx;
                  const double dy = u->y - ny;
                  if (dx * dx + dy * dy <= r2) {
                    holds = true;
                    break;
                  }
                }
                if (holds) break;
              }
            }
            run(rt, x, n, holds ? "then" : "else", c);
          },
      .price =
          [=](base::Ref<Pricer> pr, base::Ref<CNode> n, base::Ref<PriceEnv> env) {
            const std::string near = n->p["near"].asString();
            const double p = near == "cover"
                                 ? pr->k("cnd.state.inCover")
                                 : base::min(0.85, pr->k("cndWallBase") * ((n->p["radius"].asNumber()) / ((n->p["radius"].asNumber()) + 1.5)));
            const auto key = base::cat("cnd.terrain:", n->p.get("who").orElse(base::Json{}), ":", near);
            const double thenPrice = pr->slot(n, "then", branchEnv(pr, env, p, base::cat(key, ":then")));
            return thenPrice + pr->slot(n, "else", branchEnv(pr, env, 1 - p, base::cat(key, ":else")));
          },
  });
  return value;
}

}  // namespace cl::sim
