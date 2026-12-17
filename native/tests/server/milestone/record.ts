// The milestone's reference: the TypeScript LiveMatch (packages/server/src/match.ts) plays a match with the mode's
// built-in bots on every seat, from its first boundary to its end, and writes what native/tests/server/milestone.test.cpp
// must reproduce: the state hash of every window (as the server's own command log has it), the end record, and the
// commands of every window.
//
//   node native/tests/server/milestone/record.ts <mode> <map> <seed> <out.json> [max ticks]
// Run from the repository root with its node_modules. The log itself is large; the fixture keeps the number of
// windows, every 50th hash, a chain over all log lines (FNV-1a, 32 bit, as hex) and the end record.
import { mkdtempSync, readFileSync, writeFileSync } from "node:fs";
import { tmpdir } from "node:os";
import { join } from "node:path";
import { loadContent } from "../../../../packages/league/src/index.ts";
import { LiveMatch } from "../../../../packages/server/src/match.ts";
import type { SeatPlan } from "../../../../packages/server/src/match.ts";

const [modeId, mapId, seedText, out, maxText] = process.argv.slice(2);
if (!out) {
  console.error("usage: node record.ts <mode> <map> <seed> <out.json> [max ticks]");
  process.exit(2);
}
const seed = Number(seedText);
const maxTicks = maxText ? Number(maxText) : 30 * 60 * 60;
const content = loadContent(mapId, modeId);
const roster = content.mode.defaultBots ?? [];
// As Room.botFor seats the mode's default bots.
const seats: SeatPlan[] = [];
for (let seat = 0; seat < content.mode.teamSize * 2; seat++) {
  const spec = roster[seat % content.mode.teamSize];
  seats.push(spec ? { kind: "bot", bot: spec.type, lane: spec.lane } : { kind: "bot", bot: "laner", lane: content.map.lanes[0]?.id ?? "mid" });
}
const logFile = join(mkdtempSync(join(tmpdir(), "cl-milestone-")), "match.log.jsonl");
// A clock nobody moves: the match is advanced by hand, tick by tick.
const clock = { now: () => 0, setTimeout: () => null, clearTimeout: () => {} };
const match = new LiveMatch({ content, seed, seats, logFile, clock });
match.start();
while (match.running && match.world.tick < maxTicks) match.advance(300);
if (match.running) match.stop();

const lines = readFileSync(logFile, "utf8").split("\n").filter((l) => l.length > 0);
let chain = 0x811c9dc5;
for (const line of lines) {
  for (let i = 0; i < line.length; i++) chain = Math.imul(chain ^ line.charCodeAt(i), 0x01000193) >>> 0;
  chain = Math.imul(chain ^ 10, 0x01000193) >>> 0;
}
const windows = lines.slice(1, -1).map((l) => JSON.parse(l) as { w: number; h: string; c?: unknown[] });
const fixture = {
  mode: modeId,
  map: mapId,
  seed,
  maxTicks,
  seats,
  header: JSON.parse(lines[0]),
  windows: windows.length,
  commands: windows.reduce((n, w) => n + (w.c?.length ?? 0), 0),
  every50: windows.filter((w) => w.w % 50 === 0).map((w) => w.h),
  chain: chain.toString(16).padStart(8, "0"),
  end: JSON.parse(lines[lines.length - 1]),
};
writeFileSync(out, JSON.stringify(fixture) + "\n");
console.log(`${modeId} on ${mapId}, seed ${seed}: ${fixture.windows} windows, ${fixture.commands} commands, end ${JSON.stringify(fixture.end)}, chain ${fixture.chain}`);
