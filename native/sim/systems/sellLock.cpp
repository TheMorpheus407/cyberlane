// Unified post-use Program sell lock (invariant: The lock).
// Tracks dependent Augments per locked Program, validates strict AST-preserving monotonic upgrades,
// and computes per-Program and per-Augment lock expiry ticks.
#include "sim/systems/sellLock.h"

#include "sim/context.h"
#include "sim/pricing/price.h"
#include "sim/programs/runtimeTypes.h"
#include "sim/programs/scaling.h"
#include "sim/programs/types.h"
#include "sim/types.h"

namespace cl::sim {

static base::Set<std::string> INVERSE_NUMERIC_PARAMS();
static base::Set<std::string> EHP_COUPLED_BLOCKS();
static base::Set<std::string> ATTACK_COUPLED_BLOCKS();
static bool reservesStatus(std::string kind);
static bool sameSetSuperset(base::Json curVal, base::Json nextVal);
static bool amountNonDecreasing(base::Json curVal, base::Json nextVal);
static bool scalesNonDecreasing(base::Ref<CNode> cur, base::Ref<CNode> next);
static bool matchUpgradeNode(base::Array<base::Ref<CNode>> curNodes, double ci, base::Array<base::Ref<CNode>> nextNodes, double ni, bool inSelf);

/** Numeric parameters where a SMALLER value makes the Program strictly stronger (lower cost, faster cast/cooldown/interval). */
static base::Set<std::string> INVERSE_NUMERIC_PARAMS() {
  static thread_local const base::Set<std::string> value = {
      "act.active.castTime",
      "act.channel.castTime",
      "act.stage.castTime",
      "rch.time.seconds",
      "res.cost.bandwidth",
      "res.cost.energy",
      "res.cost.integrity",
      "res.cost.credits",
      "del.delay.seconds",
      "del.delay.interval",
      "del.circle.delay",
      "del.chain.delay",
      "hit.stick.delay",
      "dmg.dot.interval",
      "wld.zone.interval",
      "wld.trap.arm",
      "def.revive.delay",
      "trg.periodic.seconds",
      "trg.on_attack_hit.every",
      "trg.on_cast.every",
      "trg.on_program_hit.every",
      "vis.camouflage.detectRadius",
      "cc.pull.gap",
      "wld.clone.damageTakenMul",
      "frm.stance.tradeAmount",
      "stk.stack.threshold",
  };
  return value;
}

static base::Set<std::string> EHP_COUPLED_BLOCKS() {
  static thread_local const base::Set<std::string> value = {
      "def.heal",         "def.shield", "def.damage_reduction", "def.lifesteal",    "def.revive",  "def.rewind",
      "def.invulnerable", "def.stasis", "def.untargetable",     "def.health_floor", "def.evasion",
  };
  return value;
}

static base::Set<std::string> ATTACK_COUPLED_BLOCKS() {
  static thread_local const base::Set<std::string> value = {"trg.on_attack_hit", "del.attack", "def.empower"};
  return value;
}

/**
 * Set of Augment IDs whose purchased level affects `prog`'s power or synergy price.
 * Locking a used Program also locks these Augments from dropping below their snapshotted level,
 * while unrelated unlocked Augments remain freely sellable in the same atomic commit.
 */
base::Set<std::string> dependentAugments(base::Ref<CompiledProgram> prog) {
  const base::Set<std::string> deps;
  if (prog->maxCharges > 0) deps.add("rechargeHaste");
  for (double i = 0; i < prog->nodes.length(); i++) {
    const auto n = prog->nodes[i];
    const auto amt = n->p.get("amount").orElse(base::Json{});
    if (amt.truthy() && amt.typeOf() == "object") {
      const auto rec = amt.isArray() ? base::JsonObject{} : amt.asObject();
      for (double k = 0; k < BODY_SCALE_KEYS().length(); k++) {
        const auto sk = BODY_SCALE_KEYS()[k];
        if ((rec.get(base::str(sk)).orElse(base::Json{}).isNullish() ? 0 : rec[base::str(sk)].asNumber()) > 0)
          deps.add(BODY_SCALE_MAP()[sk]->augmentId);
      }
    }
    if (n->scales) {
      for (const auto& pName : n->scales->keys()) {
        const auto entry = n->scales->get(pName);
        if (!entry) continue;
        for (const auto& sk : entry->keys()) {
          if (entry->get(sk).orElse(0) > 0) deps.add(BODY_SCALE_MAP()[sk]->augmentId);
        }
      }
    }
    if (EHP_COUPLED_BLOCKS().has(n->block)) {
      deps.add("integrity");
      deps.add("plating");
      deps.add("firewall");
      deps.add("chassis");
      if (n->block == "def.heal" || n->block == "def.shield") deps.add("healPower");
    }
    if (n->block == "st.buff" && (n->p.get("stat").orElse(base::Json{}) == "plating" || n->p.get("stat").orElse(base::Json{}) == "firewall")) {
      deps.add("integrity");
      deps.add("chassis");
    }
    if (ATTACK_COUPLED_BLOCKS().has(n->block) || (n->block == "trg.chance" && n->p.get("on").orElse(base::Json{}) == "attack") ||
        (n->block == "st.buff" && (n->p.get("stat").orElse(base::Json{}) == "weaponPower" || n->p.get("stat").orElse(base::Json{}) == "fireRate")) ||
        n->spec->hold.has()) {
      deps.add("weapon");
      deps.add("fireRate");
      deps.add("critChance");
      deps.add("kineticPen");
      deps.add("attackRange");
    }
  }
  return deps;
}

static bool reservesStatus(std::string kind) {
  return kind != "fatigue" && kind != "portal_cd" && kind != "stack";
}

/**
 * Latest tick until which each equipped Program id of `seat` is locked from being sold, downgraded, or swapped:
 * covers `player.usedLocks` plus any live cast, channel, borrowed copy, delayed effect, projectile, finite status,
 * summon, ward, or finite zone of that Program.
 */
base::Map<std::string, double> programSellLockUntil(base::Ref<World> world, double seat) {
  const base::Map<std::string, double> locks;
  const auto bump = [&](std::string id, double until) {
    if (until > world->tick) locks.set(id, base::max(locks.get(id).orElse(0), until));
  };
  const auto fromExec = [&](base::Ref<Exec> x, double until) {
    if (x->seat != seat) return;
    const auto prog = x->copySource ? x->copySource
                                    : (x->granted == true ? base::Opt<base::Ref<CompiledProgram>>{} : base::Opt<base::Ref<CompiledProgram>>{x->prog});
    if (!prog || prog->innate == true) return;
    bump(prog->id, until);
  };
  const auto player = world->players.get(seat);
  if (!player) return locks;
  for (double i = 0; i < player->usedLocks.length(); i++) {
    const auto lock = player->usedLocks[i];
    if (lock->until > world->tick) bump(lock->prog->id, lock->until);
  }
  if (player->copy && player->copy->until > world->tick && player->copy->source->innate != true) {
    bump(player->copy->source->id, player->copy->until);
  }
  if (player->casting) {
    const auto prog = player->casting->copySource.orElse(player->casting->ps->prog);
    if (prog->innate != true) bump(prog->id, base::max(world->tick + 1, player->casting->endTick));
  }
  if (player->channel) {
    const auto prog = player->channel->exec->copySource.orElse(player->channel->ps->prog);
    if (prog->innate != true) bump(prog->id, base::max(world->tick + 1, player->channel->endTick));
  }
  for (double i = 0; i < world->fxQueue.length(); i++) {
    if (!world->fxQueue[i]->exec->standing) fromExec(world->fxQueue[i]->exec, world->tick + 1);
  }
  for (double i = 0; i < world->fxDelayed.length(); i++) {
    fromExec(world->fxDelayed[i]->exec, base::max(world->tick + 1, world->fxDelayed[i]->due));
  }
  for (double i = 0; i < world->statuses.length(); i++) {
    const auto s = world->statuses[i];
    if (s->until < FOREVER && s->until > world->tick && reservesStatus(base::str(s->kind))) fromExec(s->exec, s->until);
  }
  for (double i = 0; i < world->entities.length(); i++) {
    const auto e = world->entities[i];
    if (e->removed || !e->alive || e->obj == base::none) continue;
    const auto o = *e->obj;
    if (const auto oShot = o.tryAs<ShotObject>())
      fromExec(oShot->exec, world->tick + 1);
    else if (o.is<HomingObject>() || o.is<SummonObject>() || o.is<WardObject>()) {
      fromExec(CL_GET(o, exec), base::max(world->tick + 1, o.is<HomingObject>()   ? o.as<HomingObject>()->until
                                                           : o.is<SummonObject>() ? o.as<SummonObject>()->until
                                                                                  : o.as<WardObject>()->until));
    } else if (const auto oZone = o.tryAs<ZoneObject>(); oZone && oZone->until < FOREVER) {
      fromExec(oZone->exec, base::max(world->tick + 1, oZone->until));
    }
  }
  return locks;
}

/**
 * Per-Augment lock state derived from active `usedLocks`: maps each locked Augment ID to the minimum level
 * it must retain and the tick until which that lock lasts (plus the owning Program's name).
 */
base::Map<std::string, base::Ref<LockedAugmentFloorsResult>> lockedAugmentFloors(base::Ref<World> world, double seat) {
  const base::Map<std::string, base::Ref<LockedAugmentFloorsResult>> out;
  const auto player = world->players.get(seat);
  if (!player) return out;
  for (double i = 0; i < player->usedLocks.length(); i++) {
    const auto lock = player->usedLocks[i];
    if (lock->until <= world->tick || lock->prog->innate == true) continue;
    for (const auto& augId : lock->augments.keys()) {
      const auto lv = lock->augments.get(augId).orElse(0);
      if (lv <= 0) continue;
      const auto prev = out.get(augId);
      if (!prev) {
        out.set(augId, base::make<LockedAugmentFloorsResult>({.minLevel = lv, .until = lock->until, .programName = lock->prog->name}));
      } else {
        if (lv > prev->minLevel) prev->minLevel = lv;
        if (lock->until > prev->until) {
          prev->until = lock->until;
          prev->programName = lock->prog->name;
        }
      }
    }
  }
  return out;
}

static bool sameSetSuperset(base::Json curVal, base::Json nextVal) {
  if (!curVal.isArray() || !nextVal.isArray()) return false;
  for (double i = 0; i < curVal.asArray().length(); i++) {
    if (nextVal.asArray().indexOf(curVal[i]) < 0) return false;
  }
  return true;
}

static bool amountNonDecreasing(base::Json curVal, base::Json nextVal) {
  for (double i = 0; i < AMOUNT_KEYS().length(); i++) {
    const auto k = AMOUNT_KEYS()[i];
    if ((nextVal[k].isNullish() ? 0 : nextVal[k].asNumber()) + 1e-9 < (curVal[k].isNullish() ? 0 : curVal[k].asNumber())) return false;
  }
  return true;
}

static bool scalesNonDecreasing(base::Ref<CNode> cur, base::Ref<CNode> next) {
  if (!cur->scales) return true;
  for (const auto& pName : cur->scales->keys()) {
    const auto curEntry = cur->scales->get(pName);
    if (!curEntry) continue;
    const auto nextEntry = next->scales ? next->scales->get(pName) : base::none;
    for (const auto& sk : curEntry->keys()) {
      const auto cv = curEntry->get(sk).orElse(0);
      if (cv <= 0) continue;
      const auto nv = nextEntry ? nextEntry->get(sk).orElse(0) : 0;
      if (nv + 1e-9 < cv) return false;
    }
  }
  return true;
}

/**
 * Recursive AST check: `nextNode` preserves every block, slot, enum/bool/key mode, set target, scaling part,
 * and capability parameter of `curNode` without shrinking, swapping, or repurposing existing effects.
 */
static bool matchUpgradeNode(base::Array<base::Ref<CNode>> curNodes, double ci, base::Array<base::Ref<CNode>> nextNodes, double ni, bool inSelf) {
  const auto c = curNodes[ci];
  const auto n = nextNodes[ni];
  if (c->block != n->block) return false;
  const auto selfHere = inSelf || c->block == "del.self";
  for (const auto& pName : c->spec->params.keys()) {
    const auto ps = c->spec->params[pName];
    const auto cv = c->p.get(pName).orElse(base::Json{});
    const auto nv = n->p.get(pName).orElse(base::Json{});
    if (cv.isUndefined()) continue;
    if (nv.isUndefined()) return false;
    if (ps.is<ParamSpecEnum>() || ps.is<ParamSpecBool>() || ps.is<ParamSpecKey>()) {
      if (cv != nv) return false;
    } else if (ps.is<ParamSpecSet>()) {
      if (!sameSetSuperset(cv, nv)) return false;
    } else if (ps.is<ParamSpecAmount>()) {
      if (!amountNonDecreasing(cv, nv)) return false;
    } else if (ps.is<ParamSpecNumber>()) {
      const auto cNum = cv.asNumber();
      const auto nNum = nv.asNumber();
      if (selfHere && c->spec->hostile == true) {
        // Keep chosen self-drawback magnitudes fixed while locked.
        if (base::abs(nNum - cNum) > 1e-9) return false;
      } else if (INVERSE_NUMERIC_PARAMS().has(base::cat(c->block, ".", pName))) {
        if (nNum > cNum + 1e-9) return false;
      } else {
        if (nNum + 1e-9 < cNum) return false;
      }
    }
  }
  if (!scalesNonDecreasing(c, n)) return false;
  for (const auto& slotName : c->spec->slots.keys()) {
    const auto cKids = c->kids.get(slotName).orElse(base::Array<double>{});
    if (cKids.length() == 0) continue;
    const auto nKids = n->kids.get(slotName).orElse(base::Array<double>{});
    if (nKids.length() < cKids.length()) return false;
    const auto ss = c->spec->slots[slotName];
    if (!ss->many) {
      if (!matchUpgradeNode(curNodes, cKids[0], nextNodes, nKids[0], selfHere)) return false;
    } else {
      // Order-preserving subsequence match: every existing child stays in place; new additive children may be appended.
      double nj = 0;
      for (double cj = 0; cj < cKids.length(); cj++) {
        bool matched = false;
        while (nj < nKids.length()) {
          if (matchUpgradeNode(curNodes, cKids[cj], nextNodes, nKids[nj], selfHere)) {
            nj++;
            matched = true;
            break;
          }
          nj++;
        }
        if (!matched) return false;
      }
    }
  }
  return true;
}

/**
 * True iff `nextProg` is a strict in-place upgrade of locked `cur`: leaves every block, enum, mode, and numeric
 * capability unchanged or stronger AND leaves standalone value non-decreasing at `augments`.
 */
bool isLockedProgramUpgrade(base::Ref<MatchContext> ctx, base::Record<double> augments, base::Ref<CompiledProgram> cur,
                            base::Ref<CompiledProgram> nextProg) {
  if (cur->key == nextProg->key) return true;
  if (cur->kind != nextProg->kind || cur->proc > nextProg->proc + 1e-9) return false;
  if (!matchUpgradeNode(cur->nodes, 0, nextProg->nodes, 0, false)) return false;
  const auto curStandalone =
      priceBuild(ctx->pricing, augments, base::Array<base::Ref<CompiledProgram>>{cur}, base::Array<base::Ref<CompiledProgram>>{}, base::none, true)
          ->total;
  const auto nextStandalone = priceBuild(ctx->pricing, augments, base::Array<base::Ref<CompiledProgram>>{nextProg},
                                         base::Array<base::Ref<CompiledProgram>>{}, base::none, true)
                                  ->total;
  return nextStandalone >= curStandalone;
}

}  // namespace cl::sim
