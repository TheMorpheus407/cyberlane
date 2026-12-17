// Shopping. A bot has an opening (Programs and Augments in a fixed order) and after that buys Augments in the
// cyclic order of its persona's plan. Every purchase is one whole-build transaction.
//
// Prices are not a list: the price of a build is P(E) over the whole build, so the cost of the next step is the
// difference between two builds. The bot computes it with the public price function (a preview, exactly what a
// client shows) and binds its commit to the build revision and the cost it expects. If the server answers that
// the price has changed (a reservation, for example), the next attempt goes out unbound.
import type { BuildRequest, Command, PlayerView, ProgramDef } from "@cyberlane/sim";
import type { Brain } from "./brain.ts";

/**
 * One purchase (or sale) of an opening: an Augment level, a core catalogue step id (`stat:*`, `add:*`,
 * `prog:*`, `remove:*`), a Program, a removal, or an upgrade: the Program with the id `replace` is swapped for
 * `program` once build and purse together are worth `at` Credits (0 if left out). An upgrade whose moment has
 * not come is passed over; one whose moment has come and that the purse cannot pay yet is waited for.
 */
export type Step =
  | { augment: string }
  | { step: string; done?: (build: BuildRequest) => boolean; at?: number }
  | { program: ProgramDef }
  | { replace: string; program: ProgramDef; at?: number }
  | { remove: string; at?: number };

function cloneBuild(view: PlayerView): BuildRequest {
  return { augments: { ...view.self.build.augments }, programs: view.self.build.programs.slice() };
}

function hasProgram(build: BuildRequest, id: string): boolean {
  for (const p of build.programs ?? []) if (p.id === id) return true;
  return false;
}

function catalogueStepDone(b: Brain, build: BuildRequest, step: Extract<Step, { step: string }>, need: Record<string, number>, retired: Record<string, boolean>): boolean {
  if (step.done) return step.done(build);
  const id = step.step;
  if (id.startsWith("add:")) {
    const target = id.slice(4);
    return hasProgram(build, target) || retired[target] === true;
  }
  if (id.startsWith("remove:")) return !hasProgram(build, id.slice(7));
  if (id.startsWith("stat:") && id.endsWith(":up")) {
    const aug = id.slice(5, -3);
    need[aug] = (need[aug] ?? 0) + 1;
    return (build.augments[aug] ?? 0) >= need[aug];
  }
  if (id.startsWith("stat:") && id.endsWith(":down")) {
    const aug = id.slice(5, -5);
    return (build.augments[aug] ?? 0) <= 0;
  }
  return b.preview.findStep(build, id) === null;
}

/**
 * The next step of the bot for a given build: the first step of the opening that the build does not have yet,
 * then the persona's cyclic Augment plan. Null when nothing is left to buy. `worth` is what build and purse are
 * worth together: the moment of an upgrade is read against it. `locked` are the Programs that cannot be sold
 * right now; a step that would sell one is passed over until it can.
 */
function nextStep(b: Brain, build: BuildRequest, worth: number, locked: ReadonlySet<string>): Step | null {
  const need: Record<string, number> = {};
  // A Program that an upgrade has swapped out is not bought back by the step that first bought it.
  const retired: Record<string, boolean> = {};
  for (const step of b.opening) if ("replace" in step && !hasProgram(build, step.replace) && hasProgram(build, step.program.id)) retired[step.replace] = true;
  for (const step of b.opening) {
    if ("replace" in step) {
      // A Program used in the last 45 seconds cannot be sold: the swap waits and the plan goes on behind it.
      if (hasProgram(build, step.replace) && !hasProgram(build, step.program.id) && worth >= (step.at ?? 0) && !locked.has(step.replace)) return step;
    } else if ("remove" in step) {
      if (hasProgram(build, step.remove) && worth >= (step.at ?? 0) && !locked.has(step.remove)) return step;
    } else if ("step" in step) {
      if (!catalogueStepDone(b, build, step, need, retired) && worth >= (step.at ?? 0)) return step;
    } else if ("program" in step) {
      if (!hasProgram(build, step.program.id) && !retired[step.program.id]) return step;
    } else {
      need[step.augment] = (need[step.augment] ?? 0) + 1;
      if ((build.augments[step.augment] ?? 0) < need[step.augment]) return step;
    }
  }
  const plan = b.persona.plan ?? [];
  let total = 0;
  for (const id of Object.keys(build.augments)) total += build.augments[id];
  for (let k = 0; k < plan.length; k++) {
    const id = plan[(total + k) % plan.length];
    const data = b.init.balance.augments[id];
    // Levels have no cap: a stat drops out of the cycle only when the shop offers no further level of it.
    if (data && b.preview.findStep(build, `stat:${id}:up`)) return { augment: id };
  }
  return null;
}

function applyStep(b: Brain, build: BuildRequest, step: Step): { build: BuildRequest; price: number } | null {
  if ("step" in step) {
    const found = b.preview.findStep(build, step.step);
    return found ? { build: found.build, price: found.price } : null;
  }
  if ("augment" in step) {
    const found = b.preview.findStep(build, `stat:${step.augment}:up`);
    return found ? { build: found.build, price: found.price } : null;
  }
  if ("remove" in step) {
    const found = b.preview.findStep(build, `remove:${step.remove}`);
    return found ? { build: found.build, price: found.price } : null;
  }
  const candidate: BuildRequest = { augments: { ...build.augments }, programs: (build.programs ?? []).slice() };
  const list = candidate.programs as ProgramDef[];
  if ("replace" in step) {
    const at = list.findIndex((p) => p.id === step.replace);
    if (at >= 0) list.splice(at, 1, step.program);
    else list.push(step.program);
  } else {
    list.push(step.program);
  }
  const price = b.preview.price(candidate);
  return price < 0 ? null : { build: candidate, price };
}

/**
 * Price of the bot's next purchase, or Infinity if its plan is complete. It only changes when the build
 * changes, so it is computed once per build revision; an opening with upgrades is asked again once a second,
 * because the moment of an upgrade comes with the purse and not with the build.
 */
function sellLocked(view: PlayerView): Set<string> {
  return new Set(view.self.programs.filter((state) => (state.sellLockedUntil ?? 0) > view.tick).map((state) => state.id));
}

function keepsLockedPrograms(view: PlayerView, build: BuildRequest): boolean {
  return view.self.programs.every((state) => (state.sellLockedUntil ?? 0) <= view.tick
    || build.programs?.some((p) => p.id === state.id) === true);
}

export function nextCost(b: Brain, view: PlayerView): number {
  if (b.shop.revision === view.self.revision && (b.shop.freshUntil === undefined || view.tick < b.shop.freshUntil)) return b.shop.next;
  if (b.opening.some((s) => "replace" in s || "remove" in s || ("step" in s && s.at !== undefined))) b.shop.freshUntil = view.tick + b.init.tickRate;
  const build = cloneBuild(view);
  const step = nextStep(b, build, view.self.buildPrice + view.self.credits, sellLocked(view));
  let cost = Infinity;
  if (step !== null) {
    const next = applyStep(b, build, step);
    if (next !== null && keepsLockedPrograms(view, next.build)) cost = Math.max(0, next.price - view.self.buildPrice);
  }
  b.shop.revision = view.self.revision;
  b.shop.next = cost;
  return cost;
}

/** One transaction for everything the bot can afford right now, or null. Sending it twice costs nothing. */
export function shopCommand(b: Brain, view: PlayerView): Command | null {
  if (!view.self.canShop) return null;
  for (const ev of view.events) {
    if (ev.type === "rejected" && ev.command === "commit" && (ev.reason === "priceChanged" || ev.reason === "staleQuote")) b.shop.unbound = true;
    if (ev.type === "purchase") b.shop.unbound = false;
  }
  // A commit sent in the last window has not been applied yet; sending it again would only arrive stale.
  if (view.window - b.shop.sentWindow < 2) return null;
  if (nextCost(b, view) > view.self.credits) return null;
  // Take steps in order for as long as the whole transaction stays affordable.
  let build = cloneBuild(view);
  const base = view.self.buildPrice;
  let finalPrice = base;
  let bought = 0;
  const locked = sellLocked(view);
  for (let i = 0; i < 40; i++) {
    const step = nextStep(b, build, base + view.self.credits, locked);
    if (step === null) break;
    const next = applyStep(b, build, step);
    // A step the rules refuse (it should not happen with a tested opening) ends the shopping trip.
    if (next === null || Math.max(0, next.price - base) > view.self.credits) break;
    if (!keepsLockedPrograms(view, next.build)) break;
    build = next.build;
    finalPrice = next.price;
    bought++;
  }
  if (bought === 0) return null;
  b.shop.sentWindow = view.window;
  if (b.shop.unbound) return { type: "commit", build };
  const cost = Math.max(0, finalPrice - base);
  const sellRefund = b.init.balance.credits.sellRefund ?? 0;
  const refund = finalPrice < base ? Math.floor(sellRefund * (base - finalPrice)) : 0;
  const quote = { revision: view.self.revision, cost, refund };
  return { type: "commit", build, quote };
}
