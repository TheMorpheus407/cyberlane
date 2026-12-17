// Credits: the one place where they are granted, and passive income.
import type { MatchContext } from "../context.ts";
import type { World } from "../types.ts";
import { emitPrivate } from "./events.ts";

/** Grants whole Credits to a player and tells that player. */
export function grantCredits(world: World, seat: number, amount: number, reason: string): void {
  const credits = Math.floor(amount);
  if (credits <= 0) return;
  const p = world.players[seat];
  p.credits += credits;
  p.earned += credits;
  emitPrivate(world, seat, { type: "credits", tick: world.tick, amount: credits, reason });
}

/** Credits that passive income pays in the tick `tick`: whole Credits, spread evenly, exact over time. */
export function passiveCreditsAt(tick: number, perSecond: number, tickRate: number): number {
  return Math.floor(((tick + 1) * perSecond) / tickRate) - Math.floor((tick * perSecond) / tickRate);
}

/** Passive income is paid to every player, alive or dead. It is not announced tick by tick. */
export function passiveIncome(ctx: MatchContext, world: World): void {
  const amount = passiveCreditsAt(world.tick, ctx.rules.credits.passivePerSecond, ctx.rules.tickRate);
  if (amount <= 0) return;
  for (const p of world.players) {
    p.credits += amount;
    p.earned += amount;
  }
}

/** Total Credits a team has earned so far. */
export function teamEarned(world: World, team: number): number {
  let n = 0;
  for (const p of world.players) if (p.team === team) n += p.earned;
  return n;
}
