// Split fire delivery (del.split): sends extra homing bolts from the owner to nearby enemy units around the hit
// target, scaling child amounts by `share`. Designed for on-hit passives; Program `proc` controls how strongly the
// extra bolts trigger other on-hit Daemons so that on-hit effects do not multiply for free.
#include "sim/programs/blocks/split.h"
#include "sim/context.h"
#include "sim/programs/api.h"
#include "sim/programs/blocks/common.h"
#include "sim/programs/projectiles.h"
#include "sim/programs/runtimeTypes.h"
#include "sim/programs/scaling.h"
#include "sim/programs/types.h"
#include "sim/types.h"
#include "sim/world/entity.h"

namespace cl::sim {

static bool acceptsSplit(double team, base::Ref<CNode> n, base::Ref<Entity> u);
static base::Array<base::Ref<Entity>> pickSplitTargets(base::Ref<Rt> rt, double team, base::Ref<CNode> n, double ox, double oy, double primaryId);
static bool canPaySplit(base::Ref<Entity> e, base::Ref<RuntimeCost> cost, double credits);
static void collectSplitNodes(base::Ref<CompiledProgram> prog, base::Opt<base::Array<double>> ids, base::Array<base::Ref<CNode>> out);
static void addSplitFromList(base::Ref<Entity> attacker, base::Ref<Entity> target, double credits, base::Array<base::Ref<ProgramState>> list,
                             base::Array<base::Ref<CNode>> out);

static bool acceptsSplit(double team, base::Ref<CNode> n, base::Ref<Entity> u) {
  if (!u->alive || u->removed || u->inert || !isUnit(u)) return false;
  if (base::bitAnd(u->prot, base::bitOr(PROT_UNTARGETABLE, PROT_STASIS)) != 0) return false;
  const auto enemy = u->team != team;
  if (!enemy || !seenByTeam(u, team)) return false;
  const auto affects = n->p["affects"].asArray();
  if (affects.indexOf(base::str(u->kind)) < 0) return false;
  if (u->kind == EntityKind::structure && !u->vulnerable) return false;
  return true;
}

namespace {
struct PickSplitTargetsCand {
  base::Ref<Entity> u;
  double d2;
};
CL_FIELDS(PickSplitTargetsCand, u, d2);
}  // namespace

/** Nearest accepted secondary targets within `spread` of `(ox, oy)`, excluding `primaryId`, ordered by distance then id. */
static base::Array<base::Ref<Entity>> pickSplitTargets(base::Ref<Rt> rt, double team, base::Ref<CNode> n, double ox, double oy, double primaryId) {
  const auto spread = n->p["spread"].asNumber();
  const auto count = n->p["count"].asNumber();
  const auto near = unitsInCircle(rt, ox, oy, spread);
  const base::Array<base::Ref<PickSplitTargetsCand>> cand{};
  for (double i = 0; i < near.length(); i++) {
    const auto u = near[i];
    if (u->id == primaryId || !acceptsSplit(team, n, u)) continue;
    const auto dx = u->x - ox;
    const auto dy = u->y - oy;
    cand.push(base::make<PickSplitTargetsCand>({.u = u, .d2 = dx * dx + dy * dy}));
  }
  cand.sort([](base::Ref<PickSplitTargetsCand> a, base::Ref<PickSplitTargetsCand> b) { return base::truthyOr(a->d2 - b->d2, a->u->id - b->u->id); });
  const auto take = base::min(count, cand.length());
  const base::Array<base::Ref<Entity>> out{};
  for (double i = 0; i < take; i++) out.push(cand[i]->u);
  return out;
}

static bool canPaySplit(base::Ref<Entity> e, base::Ref<RuntimeCost> cost, double credits) {
  if (cost->credits > 0 && credits < cost->credits) return false;
  if (e->bw < cost->bandwidth || e->en < cost->energy) return false;
  if (cost->integrity > 0 && e->hp <= cost->integrity) return false;
  return true;
}

static void collectSplitNodes(base::Ref<CompiledProgram> prog, base::Opt<base::Array<double>> ids, base::Array<base::Ref<CNode>> out) {
  if (!ids) return;
  for (double i = 0; i < ids->length(); i++) {
    const auto node = prog->nodes[(*ids)[i]];
    if (node->block == "del.split") out.push(node);
  }
}

static void addSplitFromList(base::Ref<Entity> attacker, base::Ref<Entity> target, double credits, base::Array<base::Ref<ProgramState>> list,
                             base::Array<base::Ref<CNode>> out) {
  for (double i = 0; i < list.length(); i++) {
    const auto ps = list[i];
    const auto trig = ps->prog->trigger;
    if (trig == base::none) continue;
    if (trig->block == "trg.on_attack_hit") {
      if ((trig->p["affects"].asArray()).indexOf(base::str(target->kind)) < 0) continue;
      if (ps->procAcc + 1 < 1 - 1e-9 || ps->nth + 1 < (trig->p["every"].asNumber())) continue;
    } else if (trig->block == "trg.chance" && trig->p["on"].asString() == "attack") {
      if ((trig->p["affects"].asArray()).indexOf(base::str(target->kind)) < 0) continue;
      if (ps->procAcc + (trig->p["pct"].asNumber()) < 1 - 1e-9) continue;
    } else {
      continue;
    }
    if (ps->prog->maxCharges > 0 && ps->charges < 1) continue;
    if (!canPaySplit(attacker, ps->prog->cost, credits)) continue;
    collectSplitNodes(ps->prog, trig->kids.get("effects"), out);
  }
}

/**
 * Secondary targets around `target` that will be struck by `del.split` on this basic attack launch (from ready
 * `trg.on_attack_hit` / `trg.chance` Daemons or `del.attack` empower riders). Returns undefined when no split fires.
 */
base::Opt<base::Array<base::Ref<Entity>>> splitVolleyTargets(base::Ref<Rt> rt, base::Ref<Entity> attacker, base::Ref<Entity> target,
                                                             base::Opt<base::Array<base::Ref<DamageInstanceRiders>>> riders) {
  if (attacker->kind != EntityKind::operative || attacker->seat < 0 || target->team == attacker->team) return base::none;
  const auto player = rt->world->players.get(attacker->seat);
  if (!player) return base::none;
  const base::Array<base::Ref<CNode>> nodes{};
  if (riders) {
    for (double i = 0; i < riders->length(); i++) {
      const auto r = (*riders)[i];
      const auto node = r->exec->prog->nodes[r->node];
      if ((node->p["affects"].asArray()).indexOf(base::str(target->kind)) < 0) continue;
      collectSplitNodes(r->exec->prog, node->kids.get("onHit"), nodes);
    }
  }
  if (base::bitAnd(attacker->cc, CC_BREAK) == 0) {
    if (player->programs.length() > 0) addSplitFromList(attacker, target, player->credits, player->programs, nodes);
    if (player->granted.length() > 0) addSplitFromList(attacker, target, player->credits, player->granted, nodes);
  }
  if (nodes.length() == 0) return base::none;
  const base::Set<double> seen{};
  const base::Array<base::Ref<Entity>> out{};
  for (double i = 0; i < nodes.length(); i++) {
    const auto nd = nodes[i]->scales ? resolveScaledNodeForEntity(nodes[i], attacker, rt->ctx->rules->tickRate) : nodes[i];
    const auto picked = pickSplitTargets(rt, attacker->team, nd, target->x, target->y, target->id);
    for (double j = 0; j < picked.length(); j++) {
      const auto u = picked[j];
      if (seen.has(u->id)) continue;
      seen.add(u->id);
      out.push(u);
    }
  }
  return out.length() > 0 ? base::Opt<base::Array<base::Ref<Entity>>>(out) : base::none;
}

base::Ref<BlockSpec> delSplit() {
  static thread_local const base::Ref<BlockSpec> value = base::make<BlockSpec>({
      .id = "del.split",
      .axis = "del",
      .tier = 2,
      .category = Category::delivery,
      .status = BlockStatus::done,
      .summary =
          "Sends extra homing bolts from the owner to up to count other enemies within spread of the hit target, scaling child amounts by share.",
      .note = "Needs a primary target unit (inside trg.on_attack_hit or another delivery). Picks the nearest other accepted units within spread of "
              "the primary target (ties by id). Set Program proc so extra bolts trigger other on-hit Daemons only in proportion.",
      .params =
          {
              {"count", base::make<ParamSpecNumber>({.kind = ParamSpecTag::number,
                                                     .min = 1,
                                                     .max = 6,
                                                     .def = 2,
                                                     .integer = true,
                                                     .unit = "targets",
                                                     .doc = "Maximum extra units reached around the primary target."})},
              {"spread", metres(1, 12, "Maximum distance from the primary target to each extra unit.", 4)},
              {"share", base::make<ParamSpecNumber>({.kind = ParamSpecTag::number,
                                                     .min = 0.1,
                                                     .max = 1,
                                                     .def = 0.4,
                                                     .unit = "share",
                                                     .doc = "Multiplier applied to child amounts on each extra bolt."})},
              {"speed", base::make<ParamSpecNumber>({.kind = ParamSpecTag::number,
                                                     .min = 0,
                                                     .max = 80,
                                                     .def = 25,
                                                     .unit = "m/s",
                                                     .doc = "Bolt speed in metres per second; 0 lands at once."})},
              {"side", ENEMY_ONLY()},
              {"affects", AFFECTS()},
          },
      .slots = {{"effects", unitSlot("what happens to each extra unit hit by a bolt", true)}},
      .check =
          [=](base::Ref<CNode> n, base::Array<base::Ref<CNode>> /*nodes*/, base::Fn<void(std::string)> err) {
            if (!n->hasUnit) err("del.split needs a primary target unit; put it inside a delivery or a trigger");
            const auto speed = n->p["speed"].asNumber();
            if (speed > 0 && speed < 5) err("\"speed\" must be 0 (instant) or at least 5 m/s");
          },
      .multiplicity = [=](base::Ref<CNode> n, std::string, base::Array<base::Ref<CNode>>) { return n->p["count"].asNumber(); },
      .resolve =
          [=](base::Ref<Rt> rt, base::Ref<CNode> n, base::Ref<FxCtx> c, base::Ref<Exec> x) {
            const auto primary = liveUnit(rt, c->targetId);
            const auto ox = primary ? primary->x : c->x;
            const auto oy = primary ? primary->y : c->y;
            const auto share = n->p["share"].asNumber();
            const auto speed = n->p["speed"].asNumber();
            const auto picked = pickSplitTargets(rt, x->team, n, ox, oy, c->targetId);
            const auto o = ownerOf(rt, x);
            const auto sx = o->alive ? o->x : c->sx;
            const auto sy = o->alive ? o->y : c->sy;
            for (double i = 0; i < picked.length(); i++) {
              const auto u = picked[i];
              const auto k = childCtx(c);
              k->mul *= share;
              k->x = sx;
              k->y = sy;
              k->sx = sx;
              k->sy = sy;
              if (speed > 0)
                spawnHoming(rt, x, n, k, u, speed);
              else
                run(rt, x, n, "effects", hitCtx(k, u));
            }
          },
      .price =
          [=](base::Ref<Pricer> pr, base::Ref<CNode> n, base::Ref<PriceEnv> env) {
            const auto count = n->p["count"].asNumber();
            const auto spread = n->p["spread"].asNumber();
            const auto share = n->p["share"].asNumber();
            const auto speedMul = homingSpeedMul(pr, n->p["speed"].asNumber());
            // Longer spread finds secondary targets more reliably, with smooth diminishing returns.
            const auto found = spread / (spread + pr->k("splitSpreadRef"));
            // In teams, bolts hit further enemy Operatives directly; in a duel, shooting a Drone beside the enemy
            // Operative still lands split bolts on that Operative at a lane-adjacency rate.
            const auto opRaw = pr->foes > 1 ? base::min(count, pr->foes - 1) : base::min(1, pr->k("splitAdjacentOp") * count);
            const auto opTargets = opRaw * found * affectsFactor(pr, n) * speedMul;
            const auto waveSpam = !pr->sustained && !pr->chargedTrigger ? 1 + base::max(0, pr->uses - 7) * 0.08 : 1;
            const auto laneCadence = !pr->sustained && !pr->chargedTrigger && pr->g1 > 0 ? base::max(1, (pr->uses * 0.56) / pr->g1) * waveSpam : 1;
            const auto waveTargets = touchesWaves(n) ? count * found * speedMul * 2.0 * laneCadence : 0;
            const auto siegeTargets = touchesStructures(n) ? base::min(1, count * found * 0.25) * speedMul : 0;
            const auto baseW = env->w > 0 ? env->w : env->fire;
            const auto baseWFull = env->wFull > 0 ? env->wFull : env->fire;
            const auto baseN = env->n > 0 ? env->n : env->fire;
            const auto next = base::make<PriceEnv>({
                .w = baseW * opTargets,
                .wFull = baseWFull * opTargets,
                .rel = env->rel,
                .gate = env->gate,
                .self = false,
                .every = env->every,
                .cast = env->cast,
                .n = baseN * (opTargets > 0 ? opTargets : 0),
                .units = env->units * base::max(1, opTargets),
                .pve = env->pve * waveTargets,
                .siege = env->siege * siegeTargets,
                .fire = env->fire,
                .condScale = env->condScale,
                .condKeys = env->condKeys,
                .maxRange = env->maxRange,
            });
            // `share` scales Amount and % Integrity children via pr.mul without discounting non-scaling CC durations.
            const auto prevMul = pr->mul;
            pr->mul = prevMul * share;
            const auto total = pr->slot(n, "effects", next);
            pr->mul = prevMul;
            return total;
          },
  });
  return value;
}

}  // namespace cl::sim
