// Death timers, respawn in the base, and regeneration of Integrity, Bandwidth and Energy.
#include "sim/systems/respawn.h"

#include "sim/programs/derive.h"
#include "sim/programs/exec.h"
#include "sim/programs/runtime.h"
#include "sim/programs/statusHooks.h"
#include "sim/programs/types.h"
#include "sim/systems/events.h"
#include "sim/world/entity.h"

namespace cl::sim {

static void updateSortie(base::Ref<MatchContext> ctx, base::Ref<World> world, base::Ref<Entity> e);

/** Respawn delay in ticks for a death at `tick`: base plus a step per full minute of match time, capped. */
double respawnDelay(base::Ref<Rules> rules, double tick) {
  const double minutes = base::floor(tick / (60 * rules->tickRate));
  return base::min(rules->respawn->max, rules->respawn->base_ + rules->respawn->perMinute * minutes);
}

bool inOwnBase(base::Ref<MatchContext> ctx, base::Ref<Entity> e) {
  if (e->team != 0 && e->team != 1) return false;
  const auto b = ctx->bases[e->team];
  const double dx = e->x - b->x;
  const double dy = e->y - b->y;
  return dx * dx + dy * dy <= b->r * b->r;
}

void updateRespawns(base::Ref<MatchContext> ctx, base::Ref<World> world) {
  for (const auto& player : world->players) {
    const auto e = *getEntity(world, player->entityId);
    if (e->alive || e->respawnTick < 0 || world->tick < e->respawnTick) continue;
    const auto spawn = ctx->bases[player->team]->spawns[player->slot];
    e->alive = true;
    e->hp = e->maxHp;
    // Decision: an Operative comes back with full Bandwidth and Energy, as it does with full Integrity.
    e->bw = e->bwMax;
    e->en = e->enMax;
    e->x = spawn->x;
    e->y = spawn->y;
    e->prevX = e->x;
    e->prevY = e->y;
    e->facingX = player->team == 1 ? -1 : 1;
    e->facingY = 0;
    e->history.setLength(0);
    e->critAcc = 0;
    e->respawnTick = -1;
    e->killer = base::none;
    e->atkReadyTick = world->tick;
    emitSeen(world, EmitSeenType::respawn, e);
    ownerRespawned(base::make<Rt>({.ctx = ctx, .world = world}), player, e);
  }
}

/**
 * The sortie: standing in the own base keeps it armed, leaving starts its clock, damage ends it. The speed is
 * derived from `sortieUntil`, so the stats are derived again whenever the state flips.
 */
static void updateSortie(base::Ref<MatchContext> ctx, base::Ref<World> world, base::Ref<Entity> e) {
  const auto sortie = ctx->rules->sortie;
  if (sortie->ticks == 0) return;
  const bool was = world->tick < e->sortieUntil;
  if (inOwnBase(ctx, e))
    e->sortieUntil = world->tick + 1 + sortie->ticks;
  else if (was && e->hurtTick == world->tick)
    e->sortieUntil = 0;
  // The next step is the first that moves with the new state.
  const bool now = world->tick + 1 < e->sortieUntil;
  if (was != now) deriveStats(base::make<Rt>({.ctx = ctx, .world = world}), e);
}

/** Operatives regenerate slowly everywhere and quickly inside their own base (v2 section 13: all three pools). */
void regenerate(base::Ref<MatchContext> ctx, base::Ref<World> world) {
  const double fast = ctx->rules->baseRegenPerTick;
  for (const auto& player : world->players) {
    const auto e = *getEntity(world, player->entityId);
    if (!e->alive) continue;
    const bool home = (e->hp < e->maxHp || e->bw < e->bwMax || e->en < e->enMax) && inOwnBase(ctx, e);
    const auto rt = base::make<Rt>({.ctx = ctx, .world = world});
    updateSortie(ctx, world, e);
    if (e->hp < e->maxHp) {
      if (e->regen > e->baseRegen + 1e-9)
        lockProgramsByStatus(rt, e, [](std::string kind, std::string stat) { return kind == "buff" && stat == "regen"; });
      e->hp = base::min(e->maxHp, e->hp + applyHealCut(e, e->regen) + (home ? e->maxHp * fast : 0));
    }
    // st.boost "resourceRegen" (the OVERCLOCK buff) raises the regeneration of both runtime resources by a share.
    if (e->bw < e->bwMax || e->en < e->enMax) {
      if (e->resBoost > 1e-9)
        lockProgramsByStatus(rt, e, [](std::string kind, std::string stat) { return kind == "buff" && stat == "resourceRegen"; });
    }
    if (e->bw < e->bwMax) e->bw = base::min(e->bwMax, e->bw + e->bwRegen * (1 + e->resBoost) + (home ? e->bwMax * fast : 0));
    if (e->en < e->enMax) e->en = base::min(e->enMax, e->en + e->enRegen * (1 + e->resBoost) + (home ? e->enMax * fast : 0));
  }
}

}  // namespace cl::sim
