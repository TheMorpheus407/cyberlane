#include "sim/programs/blocks/interference.h"

#include "sim/pricing/price.h"
#include "sim/programs/api.h"
#include "sim/programs/blocks/common.h"
#include "sim/programs/status.h"
#include "sim/programs/validate.h"
#include "sim/systems/targeting.h"
#include "sim/world/entity.h"

namespace cl::sim {

/**
 * Computes the runtime Credit surcharge for `rawProg` against `player`'s COMPLETE current build (Augments plus all
 * equipped Programs, including build-wide synergies) and verifies `checkBuild` legality (invariant: The copy).
 * Returns null if the copier's build cannot legally hold the copied Program.
 */
base::Null<double> priceCopyAgainstBuild(base::Ref<MatchContext> ctx, base::Ref<Player> player, base::Ref<CompiledProgram> rawProg, double budget) {
  const base::Array<base::Ref<CompiledProgram>> equipped;
  for (double i = 0; i < player->programs.length(); i++) {
    const auto ps = player->programs[i];
    if (!ps->granted.orElse(false) && !ps->prog->innate.orElse(false)) equipped.push(ps->prog);
  }
  const auto probe = base::make<CompiledProgram>(*rawProg);
  probe->id = base::cat("__copy_", rawProg->id);
  // Enforce build-wide structural limits (scaling part budget, trigger cycles), allowing the temporary copy slot itself.
  const auto copySettings = base::make<ProgramSettings>(*ctx->rules->programs);
  copySettings->maxProgramsPerBuild = ctx->rules->programs->maxProgramsPerBuild + 1;
  if (checkBuild(equipped.concat(base::Array<base::Ref<CompiledProgram>>{probe}), copySettings).length() > 0) return base::none;
  const auto pc = ctx->pricing;
  const auto augments = player->build->augments;
  const double baseTotal = priceBuild(pc, augments, equipped, {}, base::none, true)->total;
  const double withCopyTotal = priceBuild(pc, augments, equipped.concat(base::Array<base::Ref<CompiledProgram>>{probe}), {}, base::none, true)->total;
  const double incremental = base::max(0, withCopyTotal - baseTotal);
  return incremental > budget ? base::ceil((incremental - budget) * COPY_OVER_BUDGET_SHARE) : 0;
}

/** Reprices `player.copy` against `player`'s current build; drops it and returns false if no longer legal. */
bool repriceCopy(base::Ref<MatchContext> ctx, base::Ref<Player> player) {
  const auto copy = player->copy;
  if (!copy) return false;
  const auto overCredits = priceCopyAgainstBuild(ctx, player, copy->rawProg, copy->budget);
  if (overCredits == base::none) {
    player->copy = base::none;
    return false;
  }
  const auto cost = *overCredits > 0 ? base::make<RuntimeCost>(*copy->rawProg->cost) : copy->rawProg->cost;
  if (*overCredits > 0) cost->credits = copy->rawProg->cost->credits + *overCredits;
  const auto prog = base::make<CompiledProgram>(*copy->state->prog);
  prog->cost = cost;
  copy->state->prog = prog;
  return true;
}

base::Ref<BlockSpec> frmCopy() {
  static thread_local const base::Ref<BlockSpec> value = base::make<BlockSpec>({
      .id = "frm.copy",
      .axis = "frm",
      .tier = 3,
      .category = Category::effect,
      .status = BlockStatus::done,
      .summary = "Copies the enemy's last seen Program cast into this slot for one cast within a hold window; over-budget copies charge a runtime "
                 "Credit share on cast.",
      .note = "Fog-safe: copies only an equipped single-stage active or channel Program that your team saw the target cast (never fog casts, never "
              "copies of copies). The copy uses your stats, pays its normal cast costs plus 25% of any incremental price above `budget` in Credits, "
              "and all of its effects end when the hold window expires. Counterplay: bait with a low-impact spell before exposing an ultimate, block "
              "the copy delivery with spell shield or dodge, or disengage until the hold window runs out.",
      .hostile = true,
      .params =
          {
              {"budget",
               base::make<ParamSpecNumber>(
                   {.min = 200,
                    .max = 3000,
                    .def = 450,
                    .unit = "Credits",
                    .doc = "Prepaid copy budget; copied Programs priced above this cap add 25% of the excess as a runtime Credit cost on cast."})},
              {"seconds", seconds(4, 20, "Hold window and maximum lifetime of the copied cast and everything it creates.", 12)},
          },
      .slots = {},
      .checkProgram =
          [](base::Ref<CNode> /*n*/, base::Array<base::Ref<CNode>> nodes, base::Fn<void(std::string)> err) {
            if (nodes[0]->block != "act.active") err("Copy requires an active Program.");
          },
      .resolve =
          [](base::Ref<Rt> rt, base::Ref<CNode> n, base::Ref<FxCtx> c, base::Ref<Exec> x) {
            const auto t = liveUnit(rt, c->targetId);
            const auto player = rt->world->players[x->seat];
            if (!t || t->kind != EntityKind::operative || t->team == x->team || !ownerOf(rt, x)->alive || player->copy) return;
            const auto source = rt->world->players[t->seat];
            // Fog rule: copy only what the copier's team actually saw this enemy release, and never a copy of a copy.
            const auto seen = source->lastSeenCast[x->team];
            const auto found =
                seen ? source->programs.find([&](base::Ref<ProgramState> ps) { return ps->prog == *seen && !ps->granted.orElse(false); })
                     : base::Opt<base::Ref<ProgramState>>(base::none);
            const base::Opt<base::Ref<CompiledProgram>> prog = found ? base::Opt<base::Ref<CompiledProgram>>(found->prog) : base::none;
            if (!prog || prog->nodes.some([&](base::Ref<CNode> node) { return node->block == "frm.copy"; })) return;
            const double budget = n->p["budget"].asNumber();
            const auto overCredits = priceCopyAgainstBuild(rt->ctx, player, *prog, budget);
            if (overCredits == base::none) return;
            const auto def = base::make<ProgramDef>(*prog->def);
            def->id = x->prog->id;
            def->name = prog->name;
            const auto cost = *overCredits > 0 ? base::make<RuntimeCost>(*prog->cost) : prog->cost;
            if (*overCredits > 0) cost->credits = prog->cost->credits + *overCredits;
            const auto stateProg = base::make<CompiledProgram>(**prog);
            stateProg->id = def->id;
            stateProg->def = def;
            stateProg->maxCharges = 1;
            stateProg->cost = cost;
            const auto state = base::make<ProgramState>({
                .prog = stateProg,
                .charges = 1,
                .fill = 0,
                .stage = 0,
                .recastUntil = 0,
                .live = base::none,
                .procAcc = 0,
                .nth = 0,
                .nextPeriodic = 0,
                .granted = true,
            });
            player->copy = base::make<PlayerCopy>({.source = x->prog,
                                                   .rawProg = *prog,
                                                   .budget = budget,
                                                   .state = state,
                                                   .until = rt->world->tick + ticksOf(rt, n->p["seconds"].asNumber())});
          },
      .value =
          [](base::Ref<Pricer> pr, base::Ref<CNode> n, base::Ref<PriceEnv> /*env*/) {
            const double secs = n->p["seconds"].asNumber();
            const double windowFactor = 0.7 + 0.3 * (secs / 12);
            return n->p["budget"].asNumber() * pr->k("copyBudgetFactor") * windowFactor;
          },
  });
  return value;
}

base::Ref<BlockSpec> ccForcedAttack() {
  static thread_local const base::Ref<BlockSpec> value = base::make<BlockSpec>({
      .id = "cc.forced_attack",
      .axis = "cc",
      .tier = 3,
      .category = Category::effect,
      .status = BlockStatus::done,
      .summary = "Forces an enemy Operative to basic-attack their nearest visible allied Operative or Drone within range.",
      .note = "Basic attacks only (no on-hit Daemons, empowered riders, or lifesteal); kill and assist credit go to the caster. Never targets unseen "
              "stealthed or cover-hidden allies. Subject to control fatigue and Control resilience. Counterplay: cleanse, spell shield, blind, "
              "evasion, or spacing allies outside the search radius.",
      .hostile = true,
      .params =
          {
              {"seconds", seconds(0.5, 3, "Duration.", 1.5)},
              {"radius", metres(2, 12, "Search radius around the target for a visible allied unit to attack.", 6)},
          },
      .slots = {},
      .resolve =
          [](base::Ref<Rt> rt, base::Ref<CNode> n, base::Ref<FxCtx> c, base::Ref<Exec> x) {
            const auto t = liveUnit(rt, c->targetId);
            if (!t || t->kind != EntityKind::operative || isCcImmune(*t)) return;
            const double searchRadius = n->p["radius"].asNumber();
            base::Opt<double> nearest = base::none;
            double best = base::Infinity;
            for (const auto& u : unitsInCircle(rt, t->x, t->y, searchRadius)) {
              if (u->id == t->id || u->team != t->team || (u->kind != EntityKind::operative && u->kind != EntityKind::drone) || !isAttackable(u))
                continue;
              // Fog rule: never reveal or target an unseen stealthed/cover-hidden ally.
              if (!seenByTeam(u, x->team)) continue;
              const double dx = t->x - u->x;
              const double dy = t->y - u->y;
              const double distance = dx * dx + dy * dy;
              if (distance > best || (distance == best && nearest.has() && u->id >= *nearest)) continue;
              nearest = u->id;
              best = distance;
            }
            if (!nearest.has()) return;
            const double ticks = hardControlTicks(rt, x, n, *t, ccTicks(*t, ticksOf(rt, n->p["seconds"].asNumber())));
            addStatus(rt, x, n, *t, StatusKind::forced_attack, base::make<StatusOptions>({.value = 1, .ticks = ticks, .anchorId = nearest}));
          },
      .value =
          [](base::Ref<Pricer> pr, base::Ref<CNode> n, base::Ref<PriceEnv> env) {
            const double radFactor = 0.75 + 0.25 * (n->p["radius"].asNumber() / 6);
            return pr->k("forcedAttackPerSecond") * appliedSeconds(pr, n->p["seconds"].asNumber(), env) * radFactor;
          },
      .lock = [](base::Ref<Pricer> pr, base::Ref<CNode> n,
                 base::Opt<base::Ref<PriceEnv>> env) { return lockShare(pr, env, n->p["seconds"].asNumber()); },
      .hold = [](base::Ref<Pricer> pr, base::Ref<CNode> n, base::Ref<PriceEnv> env) { return appliedSeconds(pr, n->p["seconds"].asNumber(), env); },
  });
  return value;
}

base::Ref<BlockSpec> neutralControl() {
  static thread_local const base::Ref<BlockSpec> value = base::make<BlockSpec>({
      .id = "msc.neutral_interaction",
      .axis = "msc",
      .tier = 3,
      .category = Category::effect,
      .status = BlockStatus::done,
      .summary = "Temporarily commandeers a camp monster so it attacks your target or nearby visible enemies within its camp leash.",
      .note = "Works on jungle camp monsters only; the pit Wrecker and Relay are excluded. Ends immediately if the commander dies; if enemies kill "
              "the commandeered monster, they receive its normal camp bounty and respawn timer. Counterplay: step outside the camp leash, kill the "
              "monster for full bounty, or interrupt the commander.",
      .hostile = true,
      .params =
          {
              {"seconds", seconds(2, 12, "Duration.", 6)},
          },
      .slots = {},
      .resolve =
          [](base::Ref<Rt> rt, base::Ref<CNode> n, base::Ref<FxCtx> c, base::Ref<Exec> x) {
            const auto t = liveUnit(rt, c->targetId);
            if (!t || t->kind != EntityKind::neutral || t->campId < 0) return;
            addStatus(rt, x, n, *t, StatusKind::commandeer,
                      base::make<StatusOptions>({.value = 1, .ticks = ticksOf(rt, n->p["seconds"].asNumber()), .key = "commandeer"}));
          },
      .price =
          [](base::Ref<Pricer> pr, base::Ref<CNode> n, base::Ref<PriceEnv> env) {
            return pr->k("neutralControlPerSecond") * appliedSeconds(pr, n->p["seconds"].asNumber(), env) * base::max(env->w, env->pve);
          },
  });
  return value;
}

}  // namespace cl::sim
