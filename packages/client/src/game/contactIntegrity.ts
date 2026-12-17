import type { ViewEvent } from "@cyberlane/protocol";

// Snapshots bracket up to a command window of hits. Use the previous bar until
// each contact tick, then reconcile regeneration and rounding with the next snapshot.
export function contactIntegrity(start: number, end: number, target: number, events: readonly ViewEvent[], tick: number): number {
  let value = start;
  let changed = false;
  let pending = false;
  for (const event of events) {
    if ((event.type !== "damage" && event.type !== "heal") || event.target !== target) continue;
    if (event.tick > tick) { pending = true; continue; }
    value += event.type === "heal" ? event.amount : -event.amount;
    changed = true;
  }
  return changed && !pending ? end : Math.max(0, value);
}

export function meterLoss(before: number, after: number, amount: number): number {
  const displayed = Math.ceil(before) - Math.ceil(after);
  // Overkill, healing and simultaneous sources can make the bar delta differ from this receipt.
  return displayed > 0 && Math.abs(displayed - amount) < 1 ? displayed : amount;
}
