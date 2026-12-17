// node packages/server/scripts/measure.ts [--mode 4v4] [--map district] [--seed 3] [--bots programs]
// Size of the view messages per command window over a whole bot match, as the server would send them to the
// seats 0 (team A) and n (team B): delta messages and, for comparison, full snapshots. Runs as fast as it can.
import { loadContent } from "@cyberlane/league";
import { encodeMessage, ViewEncoder, wireView } from "@cyberlane/protocol";
import { buildPlayerView } from "@cyberlane/sim";
import { LiveMatch } from "../src/match.ts";
import { PROGRAM_BOT_ROTATION } from "../src/room.ts";

function option(name: string, fallback: string): string {
  const i = process.argv.indexOf(`--${name}`);
  return i !== -1 ? (process.argv[i + 1] ?? fallback) : fallback;
}

const modeId = option("mode", "4v4");
const mapId = option("map", modeId === "4v4" || modeId === "4v4-human" ? "district" : "backstreet");
const seed = Number(option("seed", "3"));
const content = loadContent(mapId, modeId);
const roster = content.mode.defaultBots ?? [];
const teamSize = content.mode.teamSize;
// --bots programs: the Program bots a room uses with that bot style (same rotation as room.ts).
const programs = option("bots", "default") === "programs";
const seats = Array.from({ length: teamSize * 2 }, (_, i) => ({
  kind: "bot" as const,
  bot: programs ? PROGRAM_BOT_ROTATION[((i % teamSize) + (i < teamSize ? 0 : 3)) % PROGRAM_BOT_ROTATION.length] : roster[i % teamSize].type,
  lane: roster[i % teamSize].lane,
}));

interface Series {
  delta: number[];
  full: number[];
  entities: number[];
}
const watched = [0, teamSize];
const series = new Map<number, Series>(watched.map((s) => [s, { delta: [], full: [], entities: [] }]));
const encoders = new Map<number, ViewEncoder>(watched.map((s) => [s, new ViewEncoder()]));
const minuteOf: number[] = [];

const match = new LiveMatch({
  content,
  seed,
  seats,
  onBoundary: (m) => {
    minuteOf.push(Math.floor(m.world.tick / (30 * 60)));
    for (const seat of watched) {
      const { snapshot, events } = wireView(buildPlayerView(m.ctx, m.world, seat));
      const s = series.get(seat) as Series;
      s.delta.push(encodeMessage((encoders.get(seat) as ViewEncoder).message(snapshot, events)).length);
      s.full.push(encodeMessage({ t: "view", key: true, s: snapshot, e: events }).length);
      s.entities.push(snapshot.entities.length);
    }
  },
});
const started = performance.now();
match.start();
while (match.running && match.world.tick < 30 * 60 * 60) match.advance(3000);
match.stop();
const seconds = (performance.now() - started) / 1000;

function pct(xs: number[], p: number): number {
  const s = xs.slice().sort((a, b) => a - b);
  return s[Math.min(s.length - 1, Math.floor(p * s.length))];
}
function avg(xs: number[]): number {
  return xs.reduce((a, b) => a + b, 0) / Math.max(1, xs.length);
}

const windowsPerSecond = 30 / content.mode.windowTicks;
console.log(`${mapId} ${modeId} seed ${seed}: ${match.winnerName ?? "no winner"} after ${(match.world.tick / 1800).toFixed(1)} min, ${match.stats.windows} windows, measured in ${seconds.toFixed(1)} s`);
console.log(`boundary work per window (hash, ${seats.length} views, bots): avg ${(match.stats.boundaryMsTotal / match.stats.windows).toFixed(2)} ms, max ${match.stats.boundaryMsMax.toFixed(1)} ms`);
for (const seat of watched) {
  const s = series.get(seat) as Series;
  const d = s.delta.slice(1);
  console.log(`seat ${seat}: view message per window, bytes`);
  console.log(`  delta: avg ${avg(d).toFixed(0)}, median ${pct(d, 0.5)}, p95 ${pct(d, 0.95)}, max ${Math.max(...d)}  -> ${((avg(d) * windowsPerSecond) / 1024).toFixed(1)} KiB/s`);
  console.log(`  full snapshot for comparison: avg ${avg(s.full).toFixed(0)}, p95 ${pct(s.full, 0.95)}, max ${Math.max(...s.full)}`);
  console.log(`  entities in view: avg ${avg(s.entities).toFixed(1)}, max ${Math.max(...s.entities)}`);
  const minutes = Math.max(...minuteOf) + 1;
  const perMinute: string[] = [];
  for (let m = 0; m < minutes; m += 5) {
    const idx = minuteOf.map((x, i) => (x >= m && x < m + 5 ? i : -1)).filter((i) => i > 0);
    if (idx.length > 0) perMinute.push(`${m}-${m + 5} min ${avg(idx.map((i) => s.delta[i])).toFixed(0)}`);
  }
  console.log(`  delta avg by phase: ${perMinute.join(", ")}`);
}
