// Execution contexts, runtime resource payments, used-program locks, and standing-passive lifecycle.
#include "sim/programs/exec.h"

#include "sim/context.h"
#include "sim/programs/api.h"
#include "sim/programs/status.h"
#include "sim/programs/zones.h"
#include "sim/systems/events.h"
#include "sim/systems/sellLock.h"
#include "sim/world/entity.h"

namespace cl::sim {

static std::string standingSlot(base::Ref<CompiledProgram> prog);

base::Ref<Entity> ownerEntity(base::Ref<Rt> rt, base::Ref<Player> player) {
  return *getEntity(rt->world, player->entityId);
}

base::Ref<Activation> newActivation(base::Ref<Rt> rt) {
  return base::make<Activation>({.id = rt->world->nextExecId++, .used = {}});
}

base::Ref<Exec> newExec(base::Ref<Rt> rt, base::Ref<Player> player, base::Ref<CompiledProgram> prog, ExecKind kind, base::Ref<Activation> act,
                        bool standing) {
  return base::make<Exec>({.id = rt->world->nextExecId++,
                           .seat = player->seat,
                           .team = player->team,
                           .ownerId = player->entityId,
                           .prog = prog,
                           .kind = kind,
                           .standing = standing,
                           .act = act,
                           .augments = player->build->augments.clone()});
}

void recordUsedLock(base::Ref<Rt> rt, base::Ref<Player> player, base::Ref<CompiledProgram> prog, double minUntil) {
  const double lockTicks = rt->ctx->rules->credits->usedProgramLockTicks;
  if ((lockTicks <= 0 && minUntil <= rt->world->tick) || prog->innate == true) return;
  const double until = base::max(rt->world->tick + lockTicks, minUntil);
  // Snapshot only the Augments this Program scales with or synergises with.
  const auto deps = dependentAugments(prog);
  const base::Record<double> augments = {};
  for (const auto& augId : deps) {
    const double lv = player->build->augments.get(augId).orElse(0);
    if (lv > 0) augments.set(augId, lv);
  }
  for (double i = 0; i < player->usedLocks.length(); i++) {
    if (player->usedLocks[i]->prog->id == prog->id) {
      player->usedLocks[i]->prog = prog;
      player->usedLocks[i]->until = base::max(player->usedLocks[i]->until, until);
      for (const auto& k : augments.keys()) {
        player->usedLocks[i]->augments.set(k, base::max(player->usedLocks[i]->augments.get(k).orElse(0), augments.get(k).orElse(0)));
      }
      return;
    }
  }
  player->usedLocks.push(base::make<PlayerUsedLocks>({.prog = prog, .until = until, .augments = augments}));
}

/** Locks the owning Program(s) of any active status on `e` matching `pred` (unifies base-acting standing passives). */
void lockProgramsByStatus(base::Ref<Rt> rt, base::Ref<Entity> e, base::Fn<bool(std::string kind, std::string stat)> pred) {
  if (e->kind != EntityKind::operative || e->seat < 0 || rt->ctx->rules->credits->usedProgramLockTicks <= 0) return;
  const auto player = rt->world->players.get(e->seat);
  if (!player) return;
  const auto list = rt->world->statuses;
  for (double i = 0; i < list.length(); i++) {
    const auto s = list[i];
    if (s->targetId != e->id || s->exec->seat != e->seat || s->exec->granted.orElse(false)) continue;
    if (pred(base::str(s->kind), s->stat)) recordUsedLock(rt, *player, s->exec->copySource.orElse(s->exec->prog));
  }
}

/** Caps an expiry tick by a borrowed copy's hard lifetime (`x.expiresAt`), so no copy descendant outlives its borrow window. */
double capUntil(base::Ref<Rt> rt, base::Ref<Exec> x, double ticks) {
  const double raw = ticks >= FOREVER ? FOREVER : rt->world->tick + ticks;
  return x->expiresAt.has() ? base::min(raw, *x->expiresAt) : raw;
}

base::Ref<CNode> rootOf(base::Ref<CompiledProgram> prog) {
  return prog->nodes[0];
}

base::Null<std::string> canPay(base::Ref<Entity> e, base::Ref<RuntimeCost> cost, double credits) {
  if (cost->credits > 0 && credits < cost->credits) return "noCredits";
  if (e->bw < cost->bandwidth) return "noBandwidth";
  if (e->en < cost->energy) return "noEnergy";
  // Integrity paid as a cost cannot kill.
  if (cost->integrity > 0 && e->hp <= cost->integrity) return "noIntegrity";
  return base::none;
}

void pay(base::Ref<Entity> e, base::Ref<RuntimeCost> cost, double share) {
  e->bw -= cost->bandwidth * share;
  e->en -= cost->energy * share;
  e->hp -= cost->integrity * share;
}

/** Credits per use: taken from the owner, who is told privately. Credits are only ever spent here. */
void payCredits(base::Ref<Rt> rt, base::Ref<Player> player, base::Ref<RuntimeCost> cost) {
  if (cost->credits <= 0) return;
  player->credits -= cost->credits;
  emitPrivate(
      rt->world, player->seat,
      base::make<ViewEventCredits>({.type = ViewEventTag::credits, .tick = rt->world->tick, .amount = -cost->credits, .reason = "programCost"}));
}

static std::string standingSlot(base::Ref<CompiledProgram> prog) {
  return prog->kind == ProgramKind::toggle ? "while" : "standing";
}

bool hasStanding(base::Ref<CompiledProgram> prog) {
  const auto kids = rootOf(prog)->kids.get(standingSlot(prog));
  return kids != base::none && kids->length() > 0;
}

void startStanding(base::Ref<Rt> rt, base::Ref<Player> player, base::Ref<ProgramState> ps) {
  const auto e = ownerEntity(rt, player);
  const auto x = newExec(rt, player, ps->prog, ps->prog->kind == ProgramKind::toggle ? ExecKind::program : ExecKind::daemon, newActivation(rt), true);
  if (ps->granted.orElse(false)) x->granted = true;
  const auto c = blankCtx(e->x, e->y);
  c->hold = true;
  run(rt, x, rootOf(ps->prog), standingSlot(ps->prog), c);
  ps->live = x;
}

void stopStanding(base::Ref<Rt> rt, base::Ref<ProgramState> ps) {
  const auto x = ps->live;
  if (x == base::none) return;
  ps->live = base::none;
  removeStatuses(rt, [&](base::Ref<Status> s) { return s->exec == *x && s->until >= FOREVER; });
  removeZonesOf(rt, *x);
  const auto q = rt->world->fxQueue;
  double w = 0;
  for (double i = 0; i < q.length(); i++)
    if (q[i]->exec != *x) q.set(w++, q[i]);
  q.setLength(w);
}

double periodOf(base::Ref<Rt> rt, base::Ref<CompiledProgram> prog) {
  return prog->trigger != base::none && prog->trigger->block == "trg.periodic" ? ticksOf(rt, prog->trigger->p["seconds"].asNumber()) : 0;
}

}  // namespace cl::sim
