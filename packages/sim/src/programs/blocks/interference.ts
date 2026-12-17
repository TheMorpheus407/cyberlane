import type { MatchContext } from "../../context.ts";
import { priceBuild } from "../../pricing/price.ts";
import { isAttackable } from "../../systems/targeting.ts";
import type { Player } from "../../types.ts";
import { seenByTeam } from "../../world/entity.ts";
import { liveUnit, ownerOf, ticksOf, unitsInCircle } from "../api.ts";
import { addStatus, ccTicks, hardControlTicks, isCcImmune } from "../status.ts";
import type { BlockSpec, CompiledProgram } from "../types.ts";
import { checkBuild } from "../validate.ts";
import { appliedSeconds, lockShare, metres, seconds } from "./common.ts";

/** Runtime Credit surcharge share charged on cast for the portion of a copied Program's price above `budget`. */
export const COPY_OVER_BUDGET_SHARE = 0.25;

/**
 * Computes the runtime Credit surcharge for `rawProg` against `player`'s COMPLETE current build (Augments plus all
 * equipped Programs, including build-wide synergies) and verifies `checkBuild` legality (invariant: The copy).
 * Returns null if the copier's build cannot legally hold the copied Program.
 */
export function priceCopyAgainstBuild(ctx: MatchContext, player: Player, rawProg: CompiledProgram, budget: number): number | null {
  const equipped: CompiledProgram[] = [];
  for (let i = 0; i < player.programs.length; i++) {
    const ps = player.programs[i];
    if (!ps.granted && ps.prog.innate !== true) equipped.push(ps.prog);
  }
  const probe: CompiledProgram = { ...rawProg, id: `__copy_${rawProg.id}` };
  // Enforce build-wide structural limits (scaling part budget, trigger cycles), allowing the temporary copy slot itself.
  const copySettings = { ...ctx.rules.programs, maxProgramsPerBuild: ctx.rules.programs.maxProgramsPerBuild + 1 };
  if (checkBuild([...equipped, probe], copySettings).length > 0) return null;
  const pc = ctx.pricing;
  const augments = player.build.augments;
  const baseTotal = priceBuild(pc, augments, equipped, [], undefined, true).total;
  const withCopyTotal = priceBuild(pc, augments, [...equipped, probe], [], undefined, true).total;
  const incremental = Math.max(0, withCopyTotal - baseTotal);
  return incremental > budget ? Math.ceil((incremental - budget) * COPY_OVER_BUDGET_SHARE) : 0;
}

/** Reprices `player.copy` against `player`'s current build; drops it and returns false if no longer legal. */
export function repriceCopy(ctx: MatchContext, player: Player): boolean {
  const copy = player.copy;
  if (!copy) return false;
  const overCredits = priceCopyAgainstBuild(ctx, player, copy.rawProg, copy.budget);
  if (overCredits === null) {
    player.copy = undefined;
    return false;
  }
  const cost = overCredits > 0 ? { ...copy.rawProg.cost, credits: copy.rawProg.cost.credits + overCredits } : copy.rawProg.cost;
  copy.state.prog = { ...copy.state.prog, cost };
  return true;
}

export const frmCopy: BlockSpec = {
  id: "frm.copy", axis: "frm", tier: 3, category: "effect", status: "done", hostile: true,
  summary: "Copies the enemy's last seen Program cast into this slot for one cast within a hold window; over-budget copies charge a runtime Credit share on cast.",
  note: "Fog-safe: copies only an equipped single-stage active or channel Program that your team saw the target cast (never fog casts, never copies of copies). The copy uses your stats, pays its normal cast costs plus 25% of any incremental price above `budget` in Credits, and all of its effects end when the hold window expires. Counterplay: bait with a low-impact spell before exposing an ultimate, block the copy delivery with spell shield or dodge, or disengage until the hold window runs out.",
  params: {
    budget: { kind: "number", min: 200, max: 3000, def: 450, unit: "Credits", doc: "Prepaid copy budget; copied Programs priced above this cap add 25% of the excess as a runtime Credit cost on cast." },
    seconds: seconds(4, 20, "Hold window and maximum lifetime of the copied cast and everything it creates.", 12),
  },
  slots: {},
  checkProgram(_n, nodes, err) {
    if (nodes[0].block !== "act.active") err("Copy requires an active Program.");
  },
  resolve(rt, n, c, x) {
    const t = liveUnit(rt, c.targetId);
    const player = rt.world.players[x.seat];
    if (!t || t.kind !== "operative" || t.team === x.team || !ownerOf(rt, x).alive || player.copy) return;
    const source = rt.world.players[t.seat];
    // Fog rule: copy only what the copier's team actually saw this enemy release, and never a copy of a copy.
    const seen = source.lastSeenCast[x.team];
    const prog = seen ? source.programs.find((ps) => ps.prog === seen && !ps.granted)?.prog : undefined;
    if (!prog || prog.nodes.some((node) => node.block === "frm.copy")) return;
    const budget = n.p.budget as number;
    const overCredits = priceCopyAgainstBuild(rt.ctx, player, prog, budget);
    if (overCredits === null) return;
    const def = { ...prog.def, id: x.prog.id, name: prog.name };
    const cost = overCredits > 0 ? { ...prog.cost, credits: prog.cost.credits + overCredits } : prog.cost;
    const state = {
      prog: { ...prog, id: def.id, def, maxCharges: 1, cost },
      charges: 1, fill: 0, stage: 0, recastUntil: 0, live: null, procAcc: 0, nth: 0, nextPeriodic: 0, granted: true,
    };
    player.copy = { source: x.prog, rawProg: prog, budget, state, until: rt.world.tick + ticksOf(rt, n.p.seconds as number) };
  },
  value(pr, n) {
    const secs = n.p.seconds as number;
    const windowFactor = 0.7 + 0.3 * (secs / 12);
    return (n.p.budget as number) * pr.k("copyBudgetFactor") * windowFactor;
  },
};

export const ccForcedAttack: BlockSpec = {
  id: "cc.forced_attack", axis: "cc", tier: 3, category: "effect", status: "done", hostile: true,
  summary: "Forces an enemy Operative to basic-attack their nearest visible allied Operative or Drone within range.",
  note: "Basic attacks only (no on-hit Daemons, empowered riders, or lifesteal); kill and assist credit go to the caster. Never targets unseen stealthed or cover-hidden allies. Subject to control fatigue and Control resilience. Counterplay: cleanse, spell shield, blind, evasion, or spacing allies outside the search radius.",
  params: {
    seconds: seconds(0.5, 3, "Duration.", 1.5),
    radius: metres(2, 12, "Search radius around the target for a visible allied unit to attack.", 6),
  },
  slots: {},
  resolve(rt, n, c, x) {
    const t = liveUnit(rt, c.targetId);
    if (!t || t.kind !== "operative" || isCcImmune(t)) return;
    const searchRadius = n.p.radius as number;
    let nearest: number | undefined;
    let best = Infinity;
    for (const u of unitsInCircle(rt, t.x, t.y, searchRadius)) {
      if (u.id === t.id || u.team !== t.team || (u.kind !== "operative" && u.kind !== "drone") || !isAttackable(u)) continue;
      // Fog rule: never reveal or target an unseen stealthed/cover-hidden ally.
      if (!seenByTeam(u, x.team)) continue;
      const dx = t.x - u.x;
      const dy = t.y - u.y;
      const distance = dx * dx + dy * dy;
      if (distance > best || (distance === best && nearest !== undefined && u.id >= nearest)) continue;
      nearest = u.id;
      best = distance;
    }
    if (nearest === undefined) return;
    const ticks = hardControlTicks(rt, x, n, t, ccTicks(t, ticksOf(rt, n.p.seconds as number)));
    addStatus(rt, x, n, t, "forced_attack", { value: 1, ticks, anchorId: nearest });
  },
  value(pr, n, env) {
    const radFactor = 0.75 + 0.25 * ((n.p.radius as number) / 6);
    return pr.k("forcedAttackPerSecond") * appliedSeconds(pr, n.p.seconds as number, env) * radFactor;
  },
  lock(pr, n, env) {
    return lockShare(pr, env, n.p.seconds as number);
  },
  hold(pr, n, env) {
    return appliedSeconds(pr, n.p.seconds as number, env);
  },
};

export const neutralControl: BlockSpec = {
  id: "msc.neutral_interaction", axis: "msc", tier: 3, category: "effect", status: "done", hostile: true,
  summary: "Temporarily commandeers a camp monster so it attacks your target or nearby visible enemies within its camp leash.",
  note: "Works on jungle camp monsters only; the pit Wrecker and Relay are excluded. Ends immediately if the commander dies; if enemies kill the commandeered monster, they receive its normal camp bounty and respawn timer. Counterplay: step outside the camp leash, kill the monster for full bounty, or interrupt the commander.",
  params: { seconds: seconds(2, 12, "Duration.", 6) },
  slots: {},
  resolve(rt, n, c, x) {
    const t = liveUnit(rt, c.targetId);
    if (!t || t.kind !== "neutral" || t.campId < 0) return;
    addStatus(rt, x, n, t, "commandeer", { value: 1, ticks: ticksOf(rt, n.p.seconds as number), key: "commandeer" });
  },
  price(pr, n, env) {
    return pr.k("neutralControlPerSecond") * appliedSeconds(pr, n.p.seconds as number, env) * Math.max(env.w, env.pve);
  },
};
