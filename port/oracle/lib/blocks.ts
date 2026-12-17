// Programs for blocks that no Program of the catalogue or of the examples contains. The shop can put such a block
// into a Program (its "additions" and the steps that wrap or reshape a node); this takes those steps of the shop
// itself, so that every Program made here is one a player could have bought.
import { catalogueIds, programDefOf } from "./players.ts";

function blocksOf(node: unknown, into: Set<string>): void {
  if (Array.isArray(node)) {
    for (const k of node) blocksOf(k, into);
  } else if (node !== null && typeof node === "object") {
    const n = node as Record<string, unknown>;
    if (typeof n.block === "string") into.add(n.block);
    for (const key of Object.keys(n)) blocksOf(n[key], into);
  }
}

interface Step {
  id: string;
  kind: string;
  block: string;
  price: number;
  build: { programs?: Record<string, unknown>[] };
}

export interface MadeProgram {
  /** The block it was made for. */
  block: string;
  /** The catalogue Program it started from, and the shop step taken. */
  from: string;
  step: string;
  price: number;
  def: Record<string, unknown>;
}

/**
 * For every block of the register that no known Program contains: the cheapest Program that one shop step makes out
 * of a catalogue Program and that contains the block. Blocks the shop cannot reach in one step are returned in
 * `unreached`.
 */
export async function programsForMissingBlocks(known: string[], maxPrice: number): Promise<{ made: MadeProgram[]; unreached: string[] }> {
  const sim = await import("@cyberlane/sim");
  const league = await import("@cyberlane/league");
  const content = league.loadContent("district", "4v4");
  const preview = sim.createPreview(content.balance, content.pricing, 3, 4);
  const have = new Set<string>();
  for (const id of known) blocksOf(programDefOf(id).root, have);
  const missing = new Set(Object.keys(sim.BLOCKS).filter((b) => !have.has(b)));
  const best = new Map<string, MadeProgram>();
  for (const id of catalogueIds()) {
    const def = programDefOf(id);
    const cat = preview.catalogue({ augments: {}, programs: [def as never] }) as unknown as { steps: Step[]; programs: { steps: Step[] }[] };
    const steps = cat.steps.concat(...cat.programs.map((p) => p.steps));
    for (const step of steps) {
      const after = step.build.programs?.find((p) => p.id === id);
      if (!after || step.price > maxPrice) continue;
      const now = new Set<string>();
      blocksOf(after.root, now);
      for (const block of now) {
        if (!missing.has(block)) continue;
        const old = best.get(block);
        if (!old || step.price < old.price || (step.price === old.price && step.id < old.step)) best.set(block, { block, from: id, step: step.id, price: step.price, def: after });
      }
    }
  }
  const made = [...best.values()].sort((a, b) => (a.block < b.block ? -1 : 1));
  return { made, unreached: [...missing].filter((b) => !best.has(b)).sort() };
}
