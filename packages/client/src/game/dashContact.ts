import type { ProgramInfo } from "../programs/model.ts";
import type { ViewEvent } from "@cyberlane/protocol";

interface Body { x: number; y: number; radius: number }
interface Due { tick: number; ev: ViewEvent; dashDeadline?: number; interruptContact?: { tick: number } }

// Direct targeted damage has no server projectile. All other deliveries already have a carrier.
export function directStrike(info: ProgramInfo | null | undefined): boolean {
  return !!info?.prog.nodes.some(n => n.block === "del.target_enemy" &&
    n.kids.effects?.length === 1 && info.prog.nodes[n.kids.effects[0]].block === "dmg.direct");
}

// Late-tick projectile damage can precede the core's channel check by one tick.
export function interruptingContact<T extends Due>(queue: readonly T[], self: number, cut: number): T | undefined {
  let first: T | undefined;
  for (const contact of queue) {
    const ev = contact.ev;
    if (ev.type === "damage" && ev.target === self && ev.tick >= cut - 1 && ev.tick <= cut &&
        (!first || contact.tick < first.tick)) first = contact;
  }
  return first;
}

/** A moving target or interpolation boundary can leave the dash a frame short of the projected edge. */
export function waitForDashContact(queue: Due[], tick: number, bodies: ReadonlyMap<number, Body>): void {
  let changed = false;
  for (const item of queue) {
    if (item.tick > tick) break;
    if (item.dashDeadline === undefined || item.dashDeadline <= tick ||
      item.ev.type !== "damage" || item.ev.attacker === null) continue;
    const source = bodies.get(item.ev.attacker);
    const target = bodies.get(item.ev.target);
    if (source && target && Math.hypot(target.x-source.x,target.y-source.y) > source.radius+target.radius+0.16) {
      item.tick = Math.min(item.dashDeadline, tick + 0.25);
      changed = true;
    }
  }
  if (changed) {
    for (const item of queue) if (item.interruptContact) item.tick = item.interruptContact.tick;
    queue.sort((a,b) => a.tick-b.tick);
  }
}

export function dashTravel(info: ProgramInfo | null | undefined, source: Body, victim: Body): number {
  const nodes = info?.prog.nodes;
  if (!nodes) return 0;
  for (const delivery of nodes) {
    if (delivery.block !== "del.target_enemy") continue;
    const effects = (delivery.kids.effects ?? []).map(id => nodes[id]);
    const dash = effects.find(n => n.block === "mob.dash" && n.p.toward === "target");
    if (!dash || !effects.some(n => n.block === "dmg.direct")) continue;
    const reach = Math.max(0, Math.hypot(source.x-victim.x, source.y-victim.y)-source.radius-victim.radius);
    return Math.min(reach, Number(dash.p.distance)) / Math.max(1, Number(dash.p.speed));
  }
  return 0;
}

export function pendingDamage(queue: readonly {tick: number; ev: ViewEvent}[], target: number, tick: number): number {
  let amount = 0;
  for (const entry of queue) {
    const ev = entry.ev;
    if (ev.type === "damage" && ev.target === target && ev.tick <= tick && tick < entry.tick) amount += ev.amount;
  }
  return amount;
}
