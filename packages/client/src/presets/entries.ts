// The entries of a build order and what each means for a build. Pure.
//
// An entry is a shop catalogue step id (docs/shop-catalogue.md, "Stable Step ID Grammar") with one exception: a
// Program purchase names the instance it buys, `add:<entry>:<instance>` (`add:needle:needle`, a second copy
// `add:needle:needle-2`). Upgrades name their instance already (`prog:needle:…`). So an order says in plain words
// which Program each entry is about, and replaying it on a build that already holds the Program buys nothing.
//
// Format 1 (the build of 2026-11-23) stored a Program purchase as `add:<entry>`,
// which buys one more copy whenever it is replayed. Migrating keeps the first purchase of each Program and marks
// every later one as a repeat: it is not bought until the player confirms it as a second copy in the editor (in
// play a Program was bought twice although the second click was meant as an upgrade).
import type { BuildRequest, CatalogueStep } from "@cyberlane/sim";

export interface StepFinder {
  findStep(build: BuildRequest, stepId: string): CatalogueStep | null;
}

export interface ProgramPurchase {
  entry: string;
  /** The instance it buys; null for a repeat of an older order that waits for the player's word. */
  instance: string | null;
}

/** A Program purchase entry, or null for any other entry. */
export function programPurchase(id: string): ProgramPurchase | null {
  if (!id.startsWith("add:")) return null;
  const [, entry, instance, ...rest] = id.split(":");
  if (!entry || rest.length > 0 || instance === "") return null;
  return { entry, instance: instance ?? null };
}

export function purchaseEntry(entry: string, instance: string): string {
  return `add:${entry}:${instance}`;
}

/** The instance a Program id belongs to, as the catalogue names copies: `needle`, `needle-2`, `needle-3`. */
function entryOf(programId: string): string {
  return programId.replace(/-\d+$/, "");
}

/** What an entry does to a build: a step to buy, nothing to buy (it is in the build already), or a reason it does not fit. */
export type Resolved =
  | { kind: "step"; step: CatalogueStep }
  | { kind: "held" }
  /** `repeat`: a repeated purchase from an older order that waits for the player's word (it may be kept as a copy). */
  | { kind: "misfit"; reason: string; repeat?: true };

const NOT_IN_SHOP = "not in this game's shop for the build at that point";

/**
 * Resolves one entry against a build. A Program purchase buys exactly its instance: nothing if the build holds
 * it, a misfit if the purchase would make another instance (the order's earlier copy is missing). The old form
 * without an instance buys the Program only while the build holds none of its kind; otherwise it is a repeat
 * that waits for the player's word and is never bought. Any other entry is the shop's step or a misfit.
 */
export function resolveEntry(finder: StepFinder, build: BuildRequest, id: string): Resolved {
  const purchase = programPurchase(id);
  if (!purchase) {
    const step = finder.findStep(build, id);
    return step ? { kind: "step", step } : { kind: "misfit", reason: NOT_IN_SHOP };
  }
  const held = (build.programs ?? []).map((p) => p.id);
  if (purchase.instance === null) {
    if (held.some((p) => entryOf(p) === purchase.entry)) return { kind: "misfit", reason: "a repeat purchase from an older build order: keep it as a second copy or remove it", repeat: true };
    return resolveEntry(finder, build, purchaseEntry(purchase.entry, purchase.entry));
  }
  if (held.includes(purchase.instance)) return { kind: "held" };
  const step = finder.findStep(build, `add:${purchase.entry}`);
  if (!step) return { kind: "misfit", reason: NOT_IN_SHOP };
  const added = (step.build.programs ?? []).find((p) => !held.includes(p.id))?.id;
  if (added !== purchase.instance) return { kind: "misfit", reason: `it is the copy ${purchase.instance}, and the order's earlier copy is not in the build` };
  return { kind: "step", step };
}

/** True when an entry buys a further copy of a Program the order already bought: shown as such, in plain words. */
export function isFurtherCopy(id: string): boolean {
  const purchase = programPurchase(id);
  return purchase !== null && purchase.instance !== null && purchase.instance !== purchase.entry;
}

/**
 * The entry the editor records for a click on a starter: the instance the shop's step creates. A click on a
 * Program the build holds already records a further copy, which the editor says.
 */
export function entryForClick(finder: StepFinder, build: BuildRequest, id: string): string {
  const purchase = programPurchase(id);
  if (!purchase || purchase.instance !== null) return id;
  const step = finder.findStep(build, id);
  const held = new Set((build.programs ?? []).map((p) => p.id));
  const added = step ? (step.build.programs ?? []).find((p) => !held.has(p.id))?.id : undefined;
  return added ? purchaseEntry(purchase.entry, added) : id;
}

/** A repeat of an older order confirmed by the player: the next free copy of the Program after the entries before it. */
export function confirmRepeat(steps: readonly string[], index: number): string[] {
  const purchase = programPurchase(steps[index]);
  if (!purchase || purchase.instance !== null) return steps.slice();
  const taken = new Set<string>();
  for (let i = 0; i < index; i++) {
    const p = programPurchase(steps[i]);
    // An old-form entry before it bought the first copy if none was bought yet; otherwise it was a waiting repeat.
    if (p?.instance) taken.add(p.instance);
    else if (p && !taken.has(p.entry)) taken.add(p.entry);
  }
  let n = 2;
  while (taken.has(`${purchase.entry}-${n}`)) n++;
  const out = steps.slice();
  out[index] = purchaseEntry(purchase.entry, taken.has(purchase.entry) ? `${purchase.entry}-${n}` : purchase.entry);
  return out;
}

/**
 * Format 1 to format 2, without the shop: the first purchase of each Program (or the first after the order removed
 * it) names its instance; every further one stays a repeat that waits for the player. Returns the entries and how
 * many repeats wait.
 */
export function migrateSteps(steps: readonly string[]): { steps: string[]; repeats: number } {
  const held = new Set<string>();
  let repeats = 0;
  const out = steps.map((id) => {
    if (id.startsWith("remove:")) {
      held.delete(id.slice("remove:".length));
      return id;
    }
    const purchase = programPurchase(id);
    if (!purchase || purchase.instance !== null) {
      if (purchase?.instance) held.add(purchase.instance);
      return id;
    }
    if ([...held].some((instance) => entryOf(instance) === purchase.entry)) {
      repeats++;
      return id;
    }
    held.add(purchase.entry);
    return purchaseEntry(purchase.entry, purchase.entry);
  });
  return { steps: out, repeats };
}

export interface OrderProblem {
  index: number;
  id: string;
  reason: string;
  /** A repeated Program purchase that waits for the player's word. */
  repeat: boolean;
}

/** The entries of an order that would not be bought when it is replayed from the empty build, with the reason. */
export function checkOrder(finder: StepFinder, steps: readonly string[]): OrderProblem[] {
  let build: BuildRequest = { augments: {}, programs: [] };
  const problems: OrderProblem[] = [];
  steps.forEach((id, index) => {
    const r = resolveEntry(finder, build, id);
    if (r.kind === "step") build = r.step.build;
    else if (r.kind === "misfit") problems.push({ index, id, reason: r.reason, repeat: r.repeat === true });
  });
  return problems;
}

/** One line for the player about the problems of an order (empty when there are none). */
export function problemNote(problems: readonly OrderProblem[], fix = "Open the editor to fix it"): string {
  if (problems.length === 0) return "";
  const repeats = problems.filter((p) => p.repeat).length;
  const misfits = problems.length - repeats;
  const parts: string[] = [];
  if (repeats > 0) parts.push(`${repeats} repeat ${repeats === 1 ? "purchase waits" : "purchases wait"} for your word (second copy or remove)`);
  if (misfits > 0) parts.push(`${misfits} ${misfits === 1 ? "entry no longer fits" : "entries no longer fit"} and ${misfits === 1 ? "is" : "are"} skipped`);
  return `${parts.join("; ")}. ${fix}; nothing else is bought instead.`;
}
