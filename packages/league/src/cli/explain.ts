// node packages/league/src/cli/explain.ts --build burst [--budget 4500] [--map backstreet --mode 1v1]
//      [--set name=value,...] [--augments]
// Prints what a registered build owns at a budget and every line of its price. With --augments it prints the
// price of the first level of every Augment instead. A tool for reading the price function.
import { BUILDS } from "@cyberlane/botclient";
import { intOption, parseArgs } from "../args.ts";
import { buildAt, fromBuildSpec } from "../search/genome.ts";
import { coefficientOverrides, previewFor } from "../search/setup.ts";

function main(): number {
  const args = parseArgs(process.argv.slice(2));
  const preview = previewFor(args.options.map ?? "backstreet", args.options.mode ?? "1v1", coefficientOverrides(args.options.set));
  if (args.options.augments !== undefined) {
    for (const id of ["weapon", "fireRate", "integrity", "plating", "firewall", "mobility", "compute", "bandwidth", "energy"]) {
      console.log(`${id.padEnd(10)} first level ${String(preview.price({ augments: { [id]: 1 }, programs: [] })).padStart(5)}, fifth level ${String(preview.price({ augments: { [id]: 5 }, programs: [] }) - preview.price({ augments: { [id]: 4 }, programs: [] })).padStart(5)}`);
    }
    return 0;
  }
  const names = (args.options.build ?? "burst").split(",");
  const budget = intOption(args, "budget", 4500);
  for (const name of names) {
    const spec = BUILDS[name];
    if (!spec) throw new Error(`unknown build "${name}"`);
    const at = buildAt(fromBuildSpec(spec), budget, preview);
    const b = preview.explain({ augments: at.augments, programs: at.programs });
    if ("reason" in b) throw new Error(b.reason);
    console.log(`${name}: P(E) ${b.total} at a budget of ${budget}; Augments ${JSON.stringify(at.augments)}`);
    for (const l of b.lines) if (l.program === "") console.log(`    ${l.term.padEnd(52)} ${l.credits.toFixed(0).padStart(6)}`);
    for (const p of b.programs) {
      console.log(`  ${p.id}: ${p.credits.toFixed(0)} Credits, ${p.usesPerMinute.toFixed(1)} uses per minute, g ${p.g.toFixed(2)}`);
      for (const l of p.lines) console.log(`    ${(l.block + ": " + l.term).padEnd(52).slice(0, 70)} ${l.credits.toFixed(0).padStart(6)}`);
    }
  }
  return 0;
}

try {
  process.exitCode = main();
} catch (err) {
  console.error(err instanceof Error ? (err.stack ?? err.message) : String(err));
  process.exitCode = 1;
}
