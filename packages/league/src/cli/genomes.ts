// node packages/league/src/cli/genomes.ts [--seed 1] [--count 10] [--validate 500]
// Prints random builds of the search's generator with their prices, or (with --validate) draws many Programs and
// reports how many are legal and why the others are not. A tool for working on the generator.
import { createPrng } from "@cyberlane/sim";
import { intOption, parseArgs } from "../args.ts";
import { buildAt, describeGenome, randomLegalGenome, randomProgram } from "../search/genome.ts";
import { previewFor } from "../search/setup.ts";

function main(): number {
  const args = parseArgs(process.argv.slice(2));
  const rng = createPrng(intOption(args, "seed", 1));
  const preview = previewFor(args.options.map ?? "backstreet", args.options.mode ?? "1v1");
  if (args.options.validate !== undefined) {
    const n = intOption(args, "validate", 500);
    let legal = 0;
    const reasons: Record<string, number> = {};
    const kinds: Record<string, number> = {};
    for (let i = 0; i < n; i++) {
      const def = randomProgram(rng, "p1");
      const r = preview.validate(def);
      if (r.program) {
        legal++;
        const root = (def.root as { block: string }).block;
        kinds[root] = (kinds[root] ?? 0) + 1;
      } else {
        const why = (r.errors[0] ?? "").replace(/[0-9.]+/g, "#").slice(0, 150);
        reasons[why] = (reasons[why] ?? 0) + 1;
      }
    }
    console.log(`${legal} of ${n} random Programs are legal; by activation: ${JSON.stringify(kinds)}`);
    for (const why of Object.keys(reasons).sort((a, b) => reasons[b] - reasons[a])) console.log(`${String(reasons[why]).padStart(5)}  ${why}`);
    return 0;
  }
  const count = intOption(args, "count", 10);
  const budget = intOption(args, "budget", 4500);
  for (let i = 0; i < count; i++) {
    const g = randomLegalGenome(rng, preview);
    const at = buildAt(g, budget, preview);
    console.log(`build ${i + 1}: P(E) ${at.price} at ${budget} Credits, ${at.programs.length} Programs, Augments ${JSON.stringify(at.augments)}`);
    console.log(describeGenome(g));
    for (const p of at.programs) console.log(`    ${p.id}: ${preview.price({ augments: {}, programs: [p] })} Credits alone`);
  }
  return 0;
}

try {
  process.exitCode = main();
} catch (err) {
  console.error(err instanceof Error ? (err.stack ?? err.message) : String(err));
  process.exitCode = 1;
}
