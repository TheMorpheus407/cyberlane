// node packages/league/src/cli/objectives.ts --in <records.json>[,<records.json>...]
//
// Reads records written by `scripts.ts --out` and prints what they say about the neutral objectives (M5): how
// often each was taken, how often the team with more of one won, how that depends on the Credit lead the team
// had anyway, and how often a team that was behind came back. See objectiveStats.ts for what the numbers mean.
// Exit code: 0 fine, 1 error.
import { readFileSync } from "node:fs";
import { parseArgs } from "../args.ts";
import { formatObjectives } from "../objectiveStats.ts";
import type { MatchRecord } from "../scriptLeague.ts";

function main(): number {
  const args = parseArgs(process.argv.slice(2));
  if (args.options.help !== undefined || !args.options.in) {
    console.log("node packages/league/src/cli/objectives.ts --in <records.json>[,<records.json>...]\n\nRecords are what `npm run scripts -- <task> --out <file.json>` writes. Several files are read as one run.");
    return args.options.in ? 0 : 1;
  }
  const records: MatchRecord[] = [];
  for (const file of args.options.in.split(",")) records.push(...(JSON.parse(readFileSync(file, "utf8")) as MatchRecord[]));
  console.log(formatObjectives(records));
  return 0;
}

try {
  process.exitCode = main();
} catch (err) {
  console.error(err instanceof Error ? (err.stack ?? err.message) : String(err));
  process.exitCode = 1;
}
