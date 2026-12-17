// Death, retreat and shopping trips: when a bot leaves the field and when it comes back.
import type { Command, PlayerView } from "@cyberlane/sim";
import type { Brain } from "./brain.ts";
import { moveTo, observe } from "./brain.ts";
import { dist } from "./geometry.ts";
import { nextCost, shopCommand } from "./shop.ts";

// Fraction of Integrity below which the bot goes home no matter what.
const LAST_RESERVE = 0.15;

function enemyOperativeNear(b: Brain, view: PlayerView, range: number): boolean {
  for (const e of view.entities) {
    if (e.kind === "operative" && e.team !== b.init.team && dist(e.x, e.y, view.self.x, view.self.y) <= range) return true;
  }
  return false;
}

/** From this far away the Uplink's channel is quicker than the walk home. */
const UPLINK_FROM = 30;

/**
 * True if the bot should channel its Uplink now: it has the charge, the way home is long, nobody is near enough
 * to break the channel, and it has not been hit for two seconds.
 */
function uplinkReady(b: Brain, view: PlayerView): boolean {
  const me = view.self;
  if (me.disabled || dist(me.x, me.y, b.spawn.x, b.spawn.y) < UPLINK_FROM) return false;
  if (view.tick - b.attackedTick < 2 * b.init.tickRate || enemyOperativeNear(b, view, 14)) return false;
  for (const e of view.entities) {
    if (e.kind === "drone" && e.team !== b.init.team && dist(e.x, e.y, me.x, me.y) <= 9) return false;
  }
  for (const s of view.structures) {
    if (s.team !== b.init.team && s.status === "up" && dist(s.x, s.y, me.x, me.y) <= s.attackRange + 2) return false;
  }
  for (const p of me.programs) if (p.id === b.uplink) return p.charges >= 1;
  return false;
}

/**
 * Handles death, retreat and shopping trips. Returns the commands for this window, or null if the bot is in the
 * field and free to play.
 */
export function homeLogic(b: Brain, view: PlayerView): Command[] | null {
  observe(b, view);
  const me = view.self;
  if (!me.alive) {
    b.mode = "field";
    const buy = shopCommand(b, view);
    return buy ? [buy] : [];
  }
  const fraction = me.integrity / me.maxIntegrity;
  if (b.mode === "field") {
    const cost = nextCost(b, view);
    // A trip home pays once a good sum has come together, and never before the next purchase is affordable.
    // (Until the search bought Programs for a thousand Credits and more, this waited for 2.5 times the next
    // step, which kept expensive first purchases out of the match for minutes.)
    const wantsShop = me.credits >= Math.max(b.persona.shopAt, cost) && !enemyOperativeNear(b, view, 12);
    // Low Integrity alone is no reason to leave while no enemy Operative is around: with nobody to finish the bot
    // off it keeps pushing, and walks home only when one shows up or when it is nearly gone.
    const low = fraction < b.persona.retreatAt && (fraction < LAST_RESERVE || enemyOperativeNear(b, view, 16));
    if (low || wantsShop) b.mode = "home";
  }
  if (b.mode !== "home") {
    // Passing through the base anyway: buy.
    const buy = shopCommand(b, view);
    return buy ? [buy] : null;
  }
  // On the way home by Uplink: stand still until the channel is over (any command with the feet would end it).
  if (me.casting !== null && me.casting.kind === "channel") return [];
  if (!me.inBase && b.uplink !== null && view.tick - b.castTick >= 2 * b.init.windowTicks && uplinkReady(b, view)) {
    b.lastKey = "";
    b.castTick = view.tick;
    return [{ type: "cast", program: b.uplink }];
  }
  // The cast went out in the last window and is not in this view yet: do not walk away from it.
  if (b.uplink !== null && view.tick - b.castTick < 2 * b.init.windowTicks && !me.inBase) return [];
  if (!me.inBase || dist(me.x, me.y, b.spawn.x, b.spawn.y) > 6) return moveTo(b, view, b.spawn.x, b.spawn.y);
  const out: Command[] = [];
  const buy = shopCommand(b, view);
  if (buy) out.push(buy);
  else if (fraction >= b.persona.returnAt) b.mode = "field";
  return out;
}
