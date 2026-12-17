// node packages/league/src/cli/recipes.ts [--verbose]
// Checks the example Programs in content/programs/examples and prints their prices; with --verbose every line
// of every breakdown. Exit code: 0 all valid, 2 an example is not valid, 1 error.
import { parseArgs } from "../args.ts";
import { loadContent } from "../content.ts";
import { formatRecipes, probeRecipes } from "../recipes.ts";

function main(): number {
  const args = parseArgs(process.argv.slice(2));
  const content = loadContent("district", "4v4");
  const results = probeRecipes(content.balance, content.pricing, content.mode.windowTicks);
  console.log(formatRecipes(results, args.options.verbose !== undefined));
  return results.every((r) => r.valid) ? 0 : 2;
}

try {
  process.exitCode = main();
} catch (err) {
  console.error(err instanceof Error ? (err.stack ?? err.message) : String(err));
  process.exitCode = 1;
}
