// npm run replay -- packages/league/out/matches/district-4v4-seed1.log.jsonl
// Plays the log again without bots and compares the state hash at every window boundary.
// Exit code: 0 identical, 3 the replay diverged, 1 error.
import { readFileSync } from "node:fs";
import { parseArgs } from "../args.ts";
import { loadContent } from "../content.ts";
import { parseLog } from "../log.ts";
import { replayMatch } from "../replay.ts";

function main(): number {
  const args = parseArgs(process.argv.slice(2));
  const file = args.positional[0];
  if (!file) {
    console.error("usage: npm run replay -- <file.log.jsonl>");
    return 1;
  }
  const log = parseLog(readFileSync(file, "utf8"));
  const content = loadContent(log.header.map, log.header.mode);
  const started = process.hrtime.bigint();
  const r = replayMatch(content, log);
  const seconds = Number(process.hrtime.bigint() - started) / 1e9;
  console.log(`${log.header.map} ${log.header.mode} seed ${log.header.seed}: replayed ${r.windowsChecked} of ${log.windows.length} windows in ${seconds.toFixed(2)} s`);
  if (r.ok) {
    console.log(`  identical: every window hash matches, final tick ${r.finalTick}, final hash ${r.finalHash}, winner ${r.winner}`);
    return 0;
  }
  for (const p of r.problems) console.log(`  DIVERGED: ${p}`);
  if (r.firstMismatch >= 0) console.log(`  expected ${r.expected}, got ${r.actual}`);
  return 3;
}

try {
  process.exitCode = main();
} catch (err) {
  console.error(err instanceof Error ? err.message : String(err));
  process.exitCode = 1;
}
