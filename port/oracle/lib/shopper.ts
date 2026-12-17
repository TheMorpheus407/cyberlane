// The shopper: a scripted player that stays where it spawned (inside its base, where the shop is open) and walks
// through the shop. No bot does this: the bots buy by a fixed order, so most kinds of shop step, selling, quotes and
// every refusal would never be in a recording.
//
// Each time it acts it takes the whole catalogue of its build (the same call the client's shop makes) and picks, of
// the steps it can pay, the one whose kind and direction it has taken least often, then the one whose block and
// field it has taken least often, then the first by id: a deterministic walk that spreads over every step kind.
// Steps go out in turn as a plain commit, as a commit bound to its own price, and as a quote followed by a bound
// commit. Between the steps it sends, in a fixed rotation, the things that must be refused, and it casts what it
// owns so that the sale lock of used Programs is met.
import type { Player } from "./players.ts";

interface Step {
  id: string;
  kind: string;
  direction: string;
  block: string;
  field: string;
  cost: number;
  refund: number;
  build: { augments: Record<string, number>; programs?: { id: string }[] };
  lockedSeconds?: number;
}

interface ShopView {
  tick: number;
  window: number;
  winner: unknown;
  structures: { id: number; team: string }[];
  entities: { id: number; kind: string; team: string }[];
  self: {
    id: number;
    team: string;
    x: number;
    y: number;
    credits: number;
    revision: number;
    canShop: boolean;
    build: { augments: Record<string, number>; programs: { id: string; root?: { block?: string } }[] };
  };
  events: { type: string; seq?: number; ok?: boolean; cost?: number; refund?: number; revision?: number; reason?: string | null; command?: string }[];
}

/** What the shoppers of this process did, for the coverage report: step kinds taken, and what was sent to be refused. */
export const SHOP_STATS: { steps: Record<string, number>; fields: Record<string, number>; refusals: Record<string, number> } = { steps: {}, fields: {}, refusals: {} };

const bump = (table: Record<string, number>, key: string): void => {
  table[key] = (table[key] ?? 0) + 1;
};

export async function createShopper(init: Record<string, unknown>, params: Record<string, unknown>): Promise<Player> {
  const sim = await import("@cyberlane/sim");
  const preview = sim.createPreview(init.balance as never, init.pricing as never, init.windowTicks as number, init.teamSize as number);
  /** Windows between two actions. */
  const every = typeof params.every === "number" ? params.every : 6;
  /** Programs the build may hold; above it only steps that do not add one are taken. */
  const maxPrograms = typeof params.maxPrograms === "number" ? params.maxPrograms : 4;
  const kinds: Record<string, number> = {};
  const fields: Record<string, number> = {};
  let acts = 0;
  let nextAct = 2;
  let pendingQuote: Step | null = null;
  let refusal = 0;

  const pick = (view: ShopView): Step | null => {
    const build = { augments: { ...view.self.build.augments }, programs: view.self.build.programs.slice() };
    const cat = preview.catalogue(build as never) as unknown as { steps: Step[]; additions: Step[] };
    const seen = new Set<string>();
    const all: Step[] = [];
    for (const s of cat.steps.concat(cat.additions)) {
      if (seen.has(s.id)) continue;
      seen.add(s.id);
      all.push(s);
    }
    const have = view.self.build.programs.length;
    const can = all.filter((s) => s.cost <= view.self.credits && !(s.lockedSeconds !== undefined && s.lockedSeconds > 0) && (s.kind !== "programAdd" || have < maxPrograms));
    if (can.length === 0) return null;
    const key = (s: Step): string => `${s.kind}:${s.direction}`;
    const sub = (s: Step): string => `${s.kind}:${s.direction}:${s.block}:${s.field}`;
    can.sort((a, b) => (kinds[key(a)] ?? 0) - (kinds[key(b)] ?? 0) || (fields[sub(a)] ?? 0) - (fields[sub(b)] ?? 0) || (a.id < b.id ? -1 : a.id > b.id ? 1 : 0));
    const step = can[0];
    bump(kinds, key(step));
    bump(fields, sub(step));
    bump(SHOP_STATS.steps, key(step));
    bump(SHOP_STATS.fields, sub(step));
    return step;
  };

  // Things the core must refuse or survive, one per turn. Each is what a broken or hostile client could send.
  const refusals: { name: string; make(view: ShopView): unknown[] }[] = [
    { name: "commit bound to an old revision", make: (v) => [{ type: "commit", build: v.self.build, quote: { revision: v.self.revision - 1, cost: 0, refund: 0 } }] },
    { name: "commit bound to a wrong cost", make: (v) => [{ type: "commit", build: { augments: { ...v.self.build.augments, weapon: (v.self.build.augments.weapon ?? 0) + 1 }, programs: v.self.build.programs }, quote: { revision: v.self.revision, cost: 1, refund: 0 } }] },
    { name: "commit with an unknown Augment", make: (v) => [{ type: "commit", build: { augments: { ...v.self.build.augments, antigravity: 1 }, programs: v.self.build.programs } }] },
    { name: "commit with a negative level", make: (v) => [{ type: "commit", build: { augments: { ...v.self.build.augments, weapon: -1 }, programs: v.self.build.programs } }] },
    { name: "commit it cannot pay", make: (v) => [{ type: "commit", build: { augments: { ...v.self.build.augments, integrity: (v.self.build.augments.integrity ?? 0) + 400 }, programs: v.self.build.programs } }] },
    { name: "commit with a Program of an unknown block", make: (v) => [{ type: "commit", build: { augments: v.self.build.augments, programs: [...v.self.build.programs, { id: "ghost", name: "Ghost", root: { block: "act.nothing" } }] } }] },
    { name: "commit with two Programs of one id", make: (v) => (v.self.build.programs.length > 0 ? [{ type: "commit", build: { augments: v.self.build.augments, programs: [...v.self.build.programs, v.self.build.programs[0]] } }] : []) },
    { name: "commit without a build", make: () => [{ type: "commit" }] },
    { name: "quote of a build that is not an object", make: () => [{ type: "quote", build: 7 }, { type: "quote", build: { augments: "many" } }] },
    { name: "unknown command type", make: () => [{ type: "dance" }, null, 12, "move"] },
    { name: "move without numbers", make: () => [{ type: "move", x: "3", y: 4 }, { type: "move", x: 1 }] },
    { name: "cast of a Program it does not own", make: (v) => [{ type: "cast", program: "nosuchprogram", x: v.self.x, y: v.self.y }] },
    { name: "cast with half an aim point", make: (v) => [{ type: "cast", program: "uplink", x: v.self.x }] },
    { name: "attack on a handle that names nothing", make: () => [{ type: "attack", target: 999999 }, { type: "attack", target: -3, allowOwn: true, keep: true }] },
    { name: "cancel without a channel", make: () => [{ type: "cancel" }] },
    { name: "stop and an attack-move on the spot", make: (v) => [{ type: "stop" }, { type: "attackMove", x: v.self.x, y: v.self.y }, { type: "stop" }] },
    { name: "more commands than a window takes", make: () => Array.from({ length: 20 }, () => ({ type: "stop" })) },
    { name: "selling everything at once", make: () => [{ type: "commit", build: { augments: {} } }] },
    { name: "commit with a level above the highest", make: (v) => [{ type: "commit", build: { augments: { ...v.self.build.augments, weapon: 100000 }, programs: v.self.build.programs } }] },
    { name: "attack on itself and on its own structures", make: (v) => [{ type: "attack", target: v.self.id }, ...v.structures.filter((s) => s.team === v.self.team).slice(0, 2).map((s) => ({ type: "attack", target: s.id }))] },
    { name: "attack on an own Drone without allowOwn", make: (v) => v.entities.filter((e) => e.kind === "drone" && e.team === v.self.team).slice(0, 1).map((e) => ({ type: "attack", target: e.id })) },
    { name: "move to a point outside the map", make: () => [{ type: "move", x: -500, y: -500 }, { type: "attackMove", x: 99999, y: 99999 }, { type: "stop" }] },
    { name: "casts without the aim they need, and with one they must not have", make: (v) => v.self.build.programs.flatMap((p) => [{ type: "cast", program: p.id }, { type: "cast", program: p.id, target: v.self.id }, { type: "cast", program: p.id, target: 999999 }]).slice(0, 12) },
  ];
  /** A Program that was just cast, to be sold at the next action: the sale lock of used Programs must refuse it. */
  let sellNext: string | null = null;
  /** Windows it rests before such a cast (default 250: 25 seconds of a scripted mode), and the window a rest ends. */
  const restWindows = typeof params.rest === "number" ? params.rest : 250;
  let restUntil = 0;

  return {
    onWindow(raw) {
      const view = raw as ShopView;
      if (view.winner !== null) return [];
      const out: unknown[] = [];
      // A quote that came back: the step is committed bound to what the quote said.
      if (pendingQuote !== null) {
        const answer = view.events.find((e) => e.type === "quote");
        if (answer) {
          if (answer.ok) out.push({ type: "commit", build: pendingQuote.build, quote: { revision: answer.revision, cost: answer.cost, refund: answer.refund } });
          pendingQuote = null;
          nextAct = view.window + every;
          return out;
        }
        if (view.window > nextAct + 6) pendingQuote = null;
        return out;
      }
      if (view.window < nextAct) return out;
      nextAct = view.window + every;
      acts++;
      // Every fourth action is something to refuse; every seventh, a cast of each Program it holds.
      if (acts % 4 === 0) {
        const r = refusals[refusal++ % refusals.length];
        bump(SHOP_STATS.refusals, r.name);
        return r.make(view);
      }
      if (sellNext !== null) {
        const sold = sellNext;
        sellNext = null;
        bump(SHOP_STATS.refusals, "selling a Program right after casting it");
        return [{ type: "commit", build: { augments: view.self.build.augments, programs: view.self.build.programs.filter((p) => p.id !== sold) } }];
      }
      if (acts % 7 === 0) {
        // Right after a purchase most of these are refused: a Program that was just changed has no charge yet.
        for (const p of view.self.build.programs) out.push({ type: "cast", program: p.id, x: view.self.x + 2, y: view.self.y });
        if (out.length > 0) return out;
      }
      // Now and then it leaves the build alone for a while, so that charges fill; then it casts what it holds and
      // tries to sell one of them at the next action, which the sale lock of used Programs must refuse.
      const active = view.self.build.programs.filter((p) => p.id !== "uplink" && p.root?.block !== "act.passive");
      if (acts % 45 === 0 && active.length > 0) {
        restUntil = view.window + restWindows;
        nextAct = restUntil;
        return out;
      }
      if (restUntil > 0) {
        restUntil = 0;
        for (const p of active) out.push({ type: "cast", program: p.id, x: view.self.x + 2, y: view.self.y });
        if (active.length > 0) sellNext = active[acts % active.length].id;
        if (out.length > 0) return out;
      }
      if (!view.self.canShop) return out;
      const step = pick(view);
      if (step === null) return out;
      const mode = acts % 3;
      if (mode === 0) {
        out.push({ type: "commit", build: step.build });
      } else if (mode === 1) {
        out.push({ type: "commit", build: step.build, quote: { revision: view.self.revision, cost: step.cost, refund: step.refund } });
      } else {
        out.push({ type: "quote", build: step.build });
        pendingQuote = step;
      }
      return out;
    },
  };
}
