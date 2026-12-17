// The build order being edited: a list of entries (entries.ts) replayed from the empty build. Pure.
//
// The editor is the shop with a wallet that never runs out: every purchase appends its entry, and the build
// shown is always the replay of the list. Taking something back is taking entries out of the list; entries that
// no longer resolve after that (an upgrade of a Program whose purchase was removed) go with it. A stored order
// whose entries do not fit any more keeps them, marked with the reason, until the player removes or fixes them:
// nothing vanishes unseen and nothing else is bought in their place.
import type { BuildRequest, CatalogueStep } from "@cyberlane/sim";
import { stepTitle } from "./autoBuyPlan.ts";
import { entryForClick, isFurtherCopy, programPurchase, resolveEntry, type StepFinder } from "./entries.ts";

export interface OrderEntry {
  id: string;
  label: string;
  /** What the value becomes, e.g. "40%" or "9 m"; empty for a new Program. */
  detail: string;
  /** Negative for a switch that pays Credits back. */
  cost: number;
  /** Credits spent up to and including this entry. */
  total: number;
  /** For an entry that adds a Program: the id that Program got. */
  adds: string | null;
  /** Why the entry is not bought when the order is replayed (it is kept in the list, marked); null when it is. */
  problem: string | null;
  /** A purchase of a further copy of a Program the order bought already (said in the list in plain words). */
  furtherCopy: boolean;
  /** A repeated Program purchase from an older order that waits for the player's word. */
  waiting: boolean;
}

export interface Order {
  build: BuildRequest;
  /** The entries in order, those that do not fit included. */
  steps: string[];
  entries: OrderEntry[];
  /** How many entries do not fit (they carry `problem`). */
  problems: number;
}

export function emptyBuild(): BuildRequest {
  return { augments: {}, programs: [] };
}

function boughtEntry(order: Order, id: string, step: CatalogueStep): Order {
  const price = step.cost - step.refund;
  const total = (order.entries.at(-1)?.total ?? 0) + price;
  const before = new Set((order.build.programs ?? []).map((p) => p.id));
  const added = step.kind === "programAdd" ? (step.build.programs ?? []).find((p) => !before.has(p.id)) : undefined;
  const entry: OrderEntry = { id, label: stepTitle(step), detail: step.kind === "programAdd" ? "" : step.after, cost: price, total, adds: added?.id ?? null, problem: null, furtherCopy: isFurtherCopy(id), waiting: false };
  return { build: step.build, steps: [...order.steps, id], entries: [...order.entries, entry], problems: order.problems };
}

/**
 * The order with one more entry, or null if the shop does not offer that step for the order's build. A click on a
 * starter (`add:<entry>`) is recorded with the instance it buys; on a Program the build holds, that is a further copy.
 */
export function appendEntry(finder: StepFinder, order: Order, id: string): Order | null {
  const entryId = entryForClick(finder, order.build, id);
  const r = resolveEntry(finder, order.build, entryId);
  return r.kind === "step" ? boughtEntry(order, entryId, r.step) : null;
}

/** How a stored entry that does not fit reads in the list: a Program by its shop name where the shop knows it. */
function entryLabel(finder: StepFinder, id: string): string {
  const purchase = programPurchase(id);
  if (purchase) {
    const name = finder.findStep(emptyBuild(), `add:${purchase.entry}`)?.program?.name ?? purchase.entry;
    return purchase.instance === null ? `${name} again (a repeat)` : `${name} (${purchase.instance})`;
  }
  const parts = id.split(":");
  return parts.length > 1 ? `${parts[1]}: ${parts.slice(2).join(" ")}` : id;
}

/** A stored order replayed from the empty build: what fits is bought, what does not is kept and marked. */
export function replayOrder(finder: StepFinder, steps: readonly string[]): Order {
  let order: Order = { build: emptyBuild(), steps: [], entries: [], problems: 0 };
  for (const id of steps) {
    const r = resolveEntry(finder, order.build, id);
    if (r.kind === "step") {
      order = boughtEntry(order, id, r.step);
      continue;
    }
    const problem = r.kind === "held" ? "the order bought this Program already" : r.reason;
    const waiting = r.kind === "misfit" && r.repeat === true;
    const entry: OrderEntry = { id, label: entryLabel(finder, id), detail: "", cost: 0, total: order.entries.at(-1)?.total ?? 0, adds: null, problem, furtherCopy: false, waiting };
    order = { ...order, steps: [...order.steps, id], entries: [...order.entries, entry], problems: order.problems + 1 };
  }
  return order;
}

/** The catalogue id of a row's purchase: the shop lists a new Program under its entry id. */
export function stepIdOf(offer: { id: string; kind: CatalogueStep["kind"] }): string {
  return offer.kind === "programAdd" && !offer.id.startsWith("add:") ? `add:${offer.id}` : offer.id;
}

/**
 * The order without entry `index`, and without the entries that only fitted because of it (an upgrade of the
 * Program it bought). Entries that did not fit before stay as they were, marked.
 */
export function removeEntry(finder: StepFinder, order: Order, index: number): Order {
  let kept = order.entries.flatMap((e, i) => (i === index ? [] : [{ id: e.id, fitted: e.problem === null }]));
  for (;;) {
    const next = replayOrder(finder, kept.map((k) => k.id));
    const gone = new Set(next.entries.flatMap((e, i) => (e.problem !== null && kept[i].fitted ? [i] : [])));
    if (gone.size === 0) return next;
    kept = kept.filter((_, i) => !gone.has(i));
  }
}

/**
 * A click in the editor that undoes something bought in this order, as a change to the list: a level down takes
 * the last matching step up out; removing a Program takes out its purchase and everything bought for it. Null
 * when the order holds nothing to take out (a level the starter came with, a switch, an effect of the starter):
 * the click is then a purchase of its own and becomes an entry.
 */
export function takeBack(finder: StepFinder, order: Order, offerId: string, wanted?: BuildRequest, same?: (a: BuildRequest, b: BuildRequest) => boolean): Order | null {
  if (offerId.startsWith("remove:")) {
    const program = offerId.slice("remove:".length);
    const from = order.entries.findIndex((e) => e.adds === program);
    if (from < 0) return null;
    return replayOrder(finder, order.steps.filter((id, i) => i !== from && !(i > from && id.startsWith(`prog:${program}:`))));
  }
  if (offerId.endsWith(":remove") && wanted && same) {
    // Removing an effect this order added: the entry that added it goes (the latest whose absence gives the
    // build the click asks for), and what was bought for the effect goes with it.
    const program = offerId.split(":")[1];
    for (let i = order.steps.length - 1; i >= 0; i--) {
      if (!order.steps[i].startsWith(`prog:${program}:`) || !order.steps[i].includes(":add:")) continue;
      const without = removeEntry(finder, order, i);
      if (same(wanted, without.build)) return without;
    }
    return null;
  }
  if (!offerId.endsWith(":down")) return null;
  const up = `${offerId.slice(0, -":down".length)}:up`;
  const index = order.steps.lastIndexOf(up);
  return index < 0 ? null : removeEntry(finder, order, index);
}
