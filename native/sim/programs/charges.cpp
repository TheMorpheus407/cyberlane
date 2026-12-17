// Charges instead of cooldowns (spec v3 section 7). Every Program holds up to N charges and one number, `fill`,
// that counts toward the next one. Recharge sources are blocks (`rch.*`); each turns events of the match into
// fill. This file routes the events to the sources of the right player.
#include "sim/programs/charges.h"

#include "sim/context.h"
#include "sim/programs/exec.h"
#include "sim/programs/runtimeTypes.h"
#include "sim/programs/types.h"
#include "sim/types.h"
#include "sim/world/entity.h"

namespace cl::sim {

static double heldRechargeBoost(base::Ref<Rt> rt, base::Ref<Entity> owner);
static void rechargeList(base::Ref<Rt> rt, base::Array<base::Ref<ProgramState>> list, base::Ref<RechargeEvent> ev);
static bool hasNone(base::Ref<Player> player);
static base::Ref<RechargeEvent> event(RechargeEventType type, base::Ref<Entity> owner, std::string cls, double amount, bool viaAttack,
                                      std::string programId, bool fromHitRecharge = false, base::Null<base::Ref<Activation>> act = base::none);
static bool wantsDamageTaken(base::Array<base::Ref<ProgramState>> list, std::string cls);

/** True when a Program accelerates cooldowns/recharges (`cd.reduce`, `cd.reset`, or `st.boost` recharge). */
bool programHasCooldownAccel(base::Ref<CompiledProgram> prog) {
  for (double i = 0; i < prog->nodes.length(); i++) {
    const auto nd = prog->nodes[i];
    if (nd->block == "cd.reduce" || nd->block == "cd.reset") return true;
    if (nd->block == "st.boost" && nd->p.get("stat").orElse(base::Json{}) == "recharge") return true;
  }
  return false;
}

/** True when a Program recharges from Program hits (`rch.hit` with `with: "program"` or `"any"`). */
bool programHasHitRecharge(base::Ref<CompiledProgram> prog) {
  for (double i = 0; i < prog->sources.length(); i++) {
    const auto src = prog->sources[i];
    if (src->block == "rch.hit" && src->p.get("with").orElse(base::Json{}) != "attack") return true;
  }
  return false;
}

/** Adds progress toward the next charge. Nothing is banked beyond the maximum. */
void addFill(base::Ref<ProgramState> ps, double gain) {
  const double max = ps->prog->maxCharges;
  if (gain <= 0 || ps->charges >= max) return;
  ps->fill += gain;
  while (ps->fill >= 1 - 1e-9 && ps->charges < max) {
    ps->charges++;
    ps->fill = base::max(0, ps->fill - 1);
  }
  if (ps->charges >= max) ps->fill = 0;
}

/** Offers an event to every recharge source of every Program of a player. */
void recharge(base::Ref<Rt> rt, base::Ref<Player> player, base::Ref<RechargeEvent> ev) {
  rechargeList(rt, player->programs, ev);
  if (player->granted.length() > 0) rechargeList(rt, player->granted, ev);
}

/**
 * The recharge share that the owner's own bought Programs hold without end (an always-on passive, a toggle that is
 * on), read from the statuses as derive.ts reads them: own always-on Daemons are off under cc.break.
 */
static double heldRechargeBoost(base::Ref<Rt> rt, base::Ref<Entity> owner) {
  double held = 0;
  const bool broken = base::bitAnd(owner->cc, CC_BREAK) != 0;
  const auto list = rt->world->statuses;
  for (double i = 0; i < list.length(); i++) {
    const auto s = list[i];
    if (s->targetId != owner->id || s->kind != StatusKind::buff || s->stat != "recharge") continue;
    const auto x = s->exec;
    if (!x->standing || x->ownerId != owner->id || x->granted == true || (broken && x->kind == ExecKind::daemon)) continue;
    held += s->value;
  }
  return held;
}

static void rechargeList(base::Ref<Rt> rt, base::Array<base::Ref<ProgramState>> list, base::Ref<RechargeEvent> ev) {
  // st.boost "recharge" (the OVERCLOCK buff): every non-accelerator Program's sources fill faster by that share.
  // Structural rule (Feedback): recharge boosts that come from casts and triggers never accelerate
  // cooldown-acceleration Programs (`cd.reduce`, `cd.reset`, `st.boost` recharge) so recharge accelerators cannot
  // compound in a self-reinforcing loop. What the owner's own Programs hold without end (an always-on passive, a
  // toggle that is on) cannot loop and speeds them as it speeds every other Program, with Recharge haste: adding an
  // accelerator to a Program never takes OVERCLOCK away from it.
  const double fullFactor = 1 + ev->owner->rechargeBoost;
  const bool statusBoosted = ev->owner->rechargeBoost > ev->owner->baseRechargeHaste + 1e-9;
  // Read when an accelerator first gains: Recharge haste and the held share, capped as rechargeBoost is.
  double baseFactor = -1;
  bool heldBoosted = false;
  bool accelerated = false;
  for (double i = 0; i < list.length(); i++) {
    const auto ps = list[i];
    if (ps->charges >= ps->prog->maxCharges) continue;
    const auto sources = ps->prog->sources;
    double gain = 0;
    for (double k = 0; k < sources.length(); k++) {
      const auto src = sources[k];
      if (src->spec->gain) gain += (*src->spec->gain)(rt, src, ev, ps);
    }
    if (gain > 0) {
      const bool accel = programHasCooldownAccel(ps->prog);
      if (accel && baseFactor < 0) {
        const double held = statusBoosted ? heldRechargeBoost(rt, ev->owner) : 0;
        baseFactor = 1 + base::min(1.25, base::max(0, ev->owner->baseRechargeHaste + held));
        heldBoosted = baseFactor > 1 + base::min(1.25, base::max(0, ev->owner->baseRechargeHaste)) + 1e-9;
      }
      const double factor = accel ? baseFactor : fullFactor;
      addFill(ps, gain * factor);
      if (accel ? heldBoosted : statusBoosted) accelerated = true;
    }
  }
  // Accelerating recharge (even inside own base) marks the recharge-boost Program as in use.
  if (accelerated) lockProgramsByStatus(rt, ev->owner, [&](std::string kind, std::string stat) { return kind == "buff" && stat == "recharge"; });
}

static bool hasNone(base::Ref<Player> player) {
  return player->programs.length() == 0 && player->granted.length() == 0;
}

/** Once per tick: the sources that run on time, on standing still, on cover and on distance walked. */
void tickCharges(base::Ref<Rt> rt) {
  for (const auto& player : rt->world->players) {
    if (hasNone(player)) continue;
    const auto ev = base::make<RechargeEvent>({
        .type = RechargeEventType::tick,
        .owner = *getEntity(rt->world, player->entityId),
        .cls = "",
        .amount = 0,
        .viaAttack = false,
        .programId = "",
        .fromHitRecharge = false,
        .act = base::none,
    });
    recharge(rt, player, ev);
  }
}

static base::Ref<RechargeEvent> event(RechargeEventType type, base::Ref<Entity> owner, std::string cls, double amount, bool viaAttack,
                                      std::string programId, bool fromHitRecharge, base::Null<base::Ref<Activation>> act) {
  return base::make<RechargeEvent>({.type = type,
                                    .owner = owner,
                                    .cls = cls,
                                    .amount = amount,
                                    .viaAttack = viaAttack,
                                    .programId = programId,
                                    .fromHitRecharge = fromHitRecharge,
                                    .act = act});
}

/** A direct hit by a player's basic attack or active Program landed on `cls`. */
void noteHit(base::Ref<Rt> rt, double seat, std::string cls, bool viaAttack, std::string programId, bool fromHitRecharge,
             base::Null<base::Ref<Activation>> act) {
  const auto player = rt->world->players.get(seat);
  if (!player || hasNone(*player) || cls == "") return;
  recharge(rt, *player, event(RechargeEventType::hit, *getEntity(rt->world, player->entityId), cls, 1, viaAttack, programId, fromHitRecharge, act));
}

static bool wantsDamageTaken(base::Array<base::Ref<ProgramState>> list, std::string cls) {
  for (double i = 0; i < list.length(); i++) {
    const auto ps = list[i];
    if (ps->charges >= ps->prog->maxCharges) continue;
    const auto sources = ps->prog->sources;
    for (double k = 0; k < sources.length(); k++) {
      if (sources[k]->block == "rch.damage_taken" && sources[k]->p["classes"].asArray().indexOf(cls) >= 0) return true;
    }
  }
  return false;
}

/** A player's Operative lost actual Integrity (after shields) to a unit of class `cls`. */
void noteDamageTaken(base::Ref<Rt> rt, double seat, std::string cls, double amount) {
  const auto player = rt->world->players.get(seat);
  if (!player || hasNone(*player) || cls == "" || amount <= 0) return;
  if (!wantsDamageTaken(player->programs, cls) && !wantsDamageTaken(player->granted, cls)) return;
  const auto owner = *getEntity(rt->world, player->entityId);
  // Structural rule (Feedback): cap rolling 15 s burst (0.35 * maxHp) and 60 s sustained (0.90 * maxHp)
  // post-haste damage-taken recharge credit so shield/heal/lifesteal + rechargeHaste + rch.damage_taken
  // cannot chain mid-duel resets or immortality loops.
  const double hz = rt->ctx->rules->tickRate;
  const double minuteCutoff = rt->world->tick - 60 * hz;
  const double burstCutoff = rt->world->tick - 15 * hz;
  const auto hist = player->dmgRchHist;
  double w = 0;
  double usedMin = 0;
  double usedBurst = 0;
  for (double i = 0; i < hist.length(); i += 2) {
    if (hist[i] > minuteCutoff) {
      hist.set(w, hist[i]);
      hist.set(w + 1, hist[i + 1]);
      usedMin += hist[i + 1];
      if (hist[i] > burstCutoff) usedBurst += hist[i + 1];
      w += 2;
    }
  }
  hist.setLength(w);
  const double factor = 1 + base::max(0, owner->rechargeBoost);
  const double effIncoming = amount * factor;
  const double minCap = base::max(1, owner->maxHp * DAMAGE_TAKEN_RECHARGE_LIVES_PER_MINUTE);
  const double burstCap = base::max(1, owner->maxHp * DAMAGE_TAKEN_RECHARGE_BURST_LIVES);
  const double effCredit = base::max(0, base::min(effIncoming, minCap - usedMin, burstCap - usedBurst));
  if (effCredit <= 0) return;
  if (hist.length() >= 2 && hist[hist.length() - 2] == rt->world->tick) {
    hist.set(hist.length() - 1, hist[hist.length() - 1] + effCredit);
  } else {
    hist.push(rt->world->tick, effCredit);
  }
  recharge(rt, *player, event(RechargeEventType::damageTaken, owner, cls, effCredit / factor, false, ""));
}

/** A player dealt the killing blow to a unit of class `cls`. */
void noteLastHit(base::Ref<Rt> rt, double seat, std::string cls) {
  const auto player = rt->world->players.get(seat);
  if (!player || hasNone(*player) || cls == "") return;
  recharge(rt, *player, event(RechargeEventType::lastHit, *getEntity(rt->world, player->entityId), cls, 1, false, ""));
}

/** A player took part in the death of an enemy Operative (kill or assist). */
void noteTakedown(base::Ref<Rt> rt, double seat) {
  const auto player = rt->world->players.get(seat);
  if (!player || hasNone(*player)) return;
  recharge(rt, *player, event(RechargeEventType::takedown, *getEntity(rt->world, player->entityId), "enemyOperative", 1, false, ""));
}

/** A returning shot reached its owner. */
void noteCatch(base::Ref<Rt> rt, double seat, std::string programId) {
  const auto player = rt->world->players.get(seat);
  if (!player || hasNone(*player)) return;
  recharge(rt, *player, event(RechargeEventType::catch_, *getEntity(rt->world, player->entityId), "", 1, false, programId));
}

}  // namespace cl::sim
