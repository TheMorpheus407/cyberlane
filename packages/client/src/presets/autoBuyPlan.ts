// What auto-buy would buy now. Pure: the build, the build order and the wallet go in, a plan comes out.
//
// The plan is the longest run of the order's next entries the wallet pays for, taken as one build: the client
// commits that build in a single transaction, so several entries are bought at once and in order. An entry the
// catalogue no longer offers for the build at hand (a stat at its top level, a Program that was removed, the
// Program limit reached) is passed over and named, so that the order never hangs on it.
//
// An order holds any step of the shop's catalogue, whatever its kind and whichever way its price goes: a switch
// to a cheaper shape, a condition that lowers the price, a level taken off a starter. Such an entry pays
// Credits back, and the plan counts it so. A Program purchase names its instance (entries.ts): an order replayed
// on a build that holds that Program buys nothing for it, so a Program is never bought twice by accident.
import type { BuildRequest, CatalogueStep } from "@cyberlane/sim";
import { resolveEntry, type StepFinder } from "./entries.ts";

export type { StepFinder } from "./entries.ts";

export interface PlannedStep {
  id: string;
  label: string;
  /** Negative for a switch that pays Credits back. */
  cost: number;
}

export interface AutoBuyPlan {
  /** The build after the bought entries (the build to commit). */
  build: BuildRequest;
  bought: PlannedStep[];
  /** Ids of the entries passed over because they do not fit (entries.ts says why). */
  skipped: string[];
  /** Index of the first entry not dealt with. */
  pointer: number;
  /**
   * Sum of the bought entries, which is P(build) - P(build before). Negative when the entries together make the
   * build cheaper (a switch to a cheaper form pays Credits back).
   */
  cost: number;
  /** Credits the wallet must hold for the next entry on top of this plan, or null when the order is through. */
  needs: number | null;
}

/** How many entries one plan takes at most (a commit stays one small transaction; the rest follows at once). */
export const PLAN_LIMIT = 40;

export function planAutoBuy(finder: StepFinder, build: BuildRequest, steps: readonly string[], pointer: number, credits: number): AutoBuyPlan {
  const plan: AutoBuyPlan = { build, bought: [], skipped: [], pointer, cost: 0, needs: null };
  while (plan.pointer < steps.length && plan.bought.length < PLAN_LIMIT) {
    const id = steps[plan.pointer];
    const r = resolveEntry(finder, plan.build, id);
    if (r.kind !== "step") {
      // A Program the build holds is done; an entry that does not fit is passed over, never replaced by another.
      if (r.kind === "misfit") plan.skipped.push(id);
      plan.pointer++;
      continue;
    }
    const step = r.step;
    const price = step.cost - step.refund;
    if (plan.cost + price > credits) {
      plan.needs = plan.cost + price;
      break;
    }
    plan.build = step.build;
    plan.cost += price;
    plan.bought.push({ id, label: stepTitle(step), cost: price });
    plan.pointer++;
  }
  return plan;
}

/** How an entry reads in a list or a notice: what it is, and for Program steps on which Program. */
export function stepTitle(step: CatalogueStep): string {
  if (step.kind === "programAdd") {
    const name = step.program?.name ?? step.label;
    const copy = step.program?.id.match(/-(\d+)$/);
    return copy ? `${name} (${copy[1] === "2" ? "a second copy" : `copy ${copy[1]}`})` : name;
  }
  if (step.kind === "stat") return step.label;
  const program = step.build.programs?.find((p) => p.id === step.targetId);
  return program ? `${program.name}: ${step.label}` : step.label;
}

/**
 * How far a purchase reaches into the order when it is not auto-buy's own known commit: as far as one plan buys,
 * so that auto-buy finds its place after its own purchase whatever happened to the answer.
 */
const MANUAL_REACH = PLAN_LIMIT;

/**
 * The pointer after the build changed from `before` to `after` without a known commit of auto-buy: if the change
 * is exactly the order's next entries, the order moves on past them; any other purchase leaves it where it was.
 * Entries are read as the plan reads them: a held Program is done, an entry that does not fit is passed over.
 */
export function advanceByPurchase(
  finder: StepFinder,
  before: BuildRequest,
  after: BuildRequest,
  steps: readonly string[],
  pointer: number,
  same: (wanted: BuildRequest, actual: BuildRequest) => boolean,
  reach = MANUAL_REACH,
): number {
  let build = before;
  for (let i = pointer; i < steps.length && i < pointer + reach; i++) {
    const r = resolveEntry(finder, build, steps[i]);
    if (r.kind === "step") build = r.step.build;
    if (same(build, after)) return i + 1;
  }
  return pointer;
}

/** The notice for a purchase auto-buy made: the entries by name, repeated ones counted. */
export function purchaseNotice(bought: readonly PlannedStep[], cost: number): string {
  const counts = new Map<string, number>();
  for (const b of bought) counts.set(b.label, (counts.get(b.label) ?? 0) + 1);
  const names = Array.from(counts, ([label, n]) => (n > 1 ? `${label} ×${n}` : label));
  const shown = names.length > 4 ? `${names.slice(0, 4).join(", ")} +${names.length - 4} more` : names.join(", ");
  return `Auto-buy: ${shown} · ${cost >= 0 ? `${cost} CR` : `${-cost} CR back`}`;
}
