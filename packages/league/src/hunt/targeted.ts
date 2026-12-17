// Candidates that carry a wanted block: the hunt's way into the blocks its free search rarely reaches. A random
// build that happens to contain the block is preferred; where the genome does not produce one, a starter of the
// shop catalogue that contains the block is put in front of a random Augment order.
import { readFileSync } from "node:fs";
import { join } from "node:path";
import type { BuildSpec } from "@cyberlane/botclient";
import type { Preview, Prng, ProgramDef } from "@cyberlane/sim";
import { CONTENT_DIR } from "../content.ts";
import type { Genome } from "../search/genome.ts";
import { fromBuildSpec, randomLegalGenome, toBuildSpec } from "../search/genome.ts";
import { blocksOfSpec } from "./blockCoverage.ts";
import type { PriceBand } from "./seeds.ts";
import { fitSpecToBand, openingBuildPrice, randomBandGenome } from "./seeds.ts";

/** Random builds tried per wanted block before the catalogue's starters are used. */
const RANDOM_TRIES = 40;

let starters: ProgramDef[] | null = null;

/** The ready-made Programs of the shop catalogue. */
export function catalogueStarters(): ProgramDef[] {
  if (starters === null) {
    const raw = JSON.parse(readFileSync(join(CONTENT_DIR, "catalogue.json"), "utf8")) as { programs: { def: ProgramDef }[] };
    starters = raw.programs.map((p) => p.def);
  }
  return starters;
}

function carries(spec: BuildSpec, block: string): boolean {
  return blocksOfSpec(spec).includes(block);
}

/** A legal build inside the band whose played opening contains `block`, or null if none could be made. */
export function targetedCandidate(rng: Prng, preview: Preview, band: PriceBand, block: string): { genome: Genome; spec: BuildSpec; origin: string } | null {
  for (let i = 0; i < RANDOM_TRIES; i++) {
    const { genome } = randomBandGenome(rng, preview, band);
    const spec = fitSpecToBand(preview, toBuildSpec(genome, "tmp"), band.maxCredits);
    if (carries(spec, block)) return { genome, spec, origin: `random with ${block}` };
  }
  const withBlock = catalogueStarters().filter((def) => carries({ ...toBuildSpec({ steps: [{ program: def }], plan: ["weapon"] }, "tmp") }, block));
  for (let i = 0; i < withBlock.length; i++) {
    const def = withBlock[(rng.int(withBlock.length) + i) % withBlock.length];
    const base = randomLegalGenome(rng, preview);
    // The starter first, then the random build's Augment steps: its Programs would only dilute the block.
    const genome: Genome = { steps: [{ program: def }, ...base.steps.filter((s) => "augment" in s)], plan: base.plan };
    const spec = fitSpecToBand(preview, toBuildSpec(genome, "tmp"), band.maxCredits);
    if (carries(spec, block) && openingBuildPrice(preview, spec) >= 0) return { genome: fromBuildSpec(spec), spec, origin: `starter ${def.id} for ${block}` };
  }
  return null;
}
