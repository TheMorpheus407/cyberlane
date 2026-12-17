// node packages/league/src/cli/reference.ts [--check]
// Writes docs/design/programs-reference.md (block register, parameters, price coefficients) from code and data.
// With --check it writes nothing and reports whether the file is up to date. Exit code: 0 ok, 2 out of date.
import { readFileSync, writeFileSync } from "node:fs";
import { join } from "node:path";
import { parseArgs } from "../args.ts";
import { CONTENT_DIR, loadContent } from "../content.ts";
import { programsReference } from "../reference.ts";

function main(): number {
  const args = parseArgs(process.argv.slice(2));
  const file = join(CONTENT_DIR, "..", "docs", "design", "programs-reference.md");
  const text = programsReference(loadContent("district", "4v4").pricing);
  if (args.options.check !== undefined) {
    const same = readFileSync(file, "utf8") === text;
    console.log(same ? "programs-reference.md is up to date" : "programs-reference.md is out of date: run this command without --check");
    return same ? 0 : 2;
  }
  writeFileSync(file, text);
  console.log(`wrote ${file}`);
  return 0;
}

try {
  process.exitCode = main();
} catch (err) {
  console.error(err instanceof Error ? (err.stack ?? err.message) : String(err));
  process.exitCode = 1;
}
