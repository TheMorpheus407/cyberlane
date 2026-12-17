// npm run perf [-- --seconds 10] [-- --json out.json]
//
// Speed against the machine's real clock, measured on purpose and on a quiet machine. The test suite checks what the
// code does against clocks the tests move themselves (packages/server/test/clock.ts); whether the real thing keeps
// pace is a measurement, and it lives here, with its thresholds:
//
//   match speed     a headless match (league runMatch, bots only) runs faster than real time by a wide margin:
//                   more than 1 game minute per second (60 times real time), Backstreet 1v1 seed 3, District 4v4
//                   seed 1. (Was an assertion in packages/league/test/match.test.ts.)
//   server pace     a District 4v4 against bots at speed 1, watched by a WebSocket client: 30 ± 3 ticks and 10 ± 1.5
//                   views a second (one view per command window of 3 ticks), every view on a window boundary, no
//                   backlog dropped. (Was the test "tick: real time runs at 30 ticks per second ..." of the server.)
//   cli --help      `node packages/league/src/cli/scripts.ts --help` answers within 10 s. (Was a bound in
//                   packages/league/test/balance-tools.test.ts.)
//
// The load average at the start is printed with the result; above a quarter of the cores the run says that the
// machine was not quiet and the numbers do not count. Exit code 0 if every threshold held, 1 otherwise.
import { spawnSync } from "node:child_process";
import { writeFileSync } from "node:fs";
import { availableParallelism, loadavg } from "node:os";
import { dirname, join } from "node:path";
import { fileURLToPath } from "node:url";
import { loadContent, runMatch } from "@cyberlane/league";
import type { ServerMessage, ViewMessage } from "@cyberlane/protocol";
import { PROTOCOL_VERSION, ViewDecoder } from "@cyberlane/protocol";
import { DEFAULT_CATALOGUE, MAX_BUILD_SCALE_PARTS, buildCatalogue, countProgramScaleParts, createContext, createWorld, findStep, normaliseBuild, quoteBuild } from "@cyberlane/sim";
import { WebSocket } from "ws";
import type { LiveMatch } from "../src/index.ts";
import { startServer } from "../src/index.ts";

const repo = join(dirname(fileURLToPath(import.meta.url)), "..", "..", "..");

function option(name: string, fallback: string): string {
  const i = process.argv.indexOf(`--${name}`);
  return i !== -1 ? (process.argv[i + 1] ?? fallback) : fallback;
}

interface Row {
  measure: string;
  value: number;
  unit: string;
  threshold: string;
  ok: boolean;
  note?: string;
}

const rows: Row[] = [];
const row = (r: Row): void => {
  rows.push(r);
  const value = r.unit === "" ? String(r.value) : `${r.value.toFixed(r.value >= 100 ? 0 : 2)} ${r.unit}`;
  console.log(`${r.ok ? "ok  " : "FAIL"}  ${r.measure.padEnd(40)} ${value.padStart(16)}   ${r.threshold}${r.note ? `   (${r.note})` : ""}`);
};

const cores = availableParallelism();
const load0 = loadavg()[0];
console.log(`Cyberlane perf: node ${process.version}, ${cores} cores, load ${load0.toFixed(1)} at the start`);
console.log("");

// ---- 1. headless match speed ----------------------------------------------------------------------------------
for (const [map, mode, seed] of [
  ["backstreet", "1v1", 3],
  ["district", "4v4", 1],
] as const) {
  const { summary } = runMatch(loadContent(map, mode), { seed });
  row({
    measure: `match speed ${map} ${mode} seed ${seed}`,
    value: summary.gameMinutesPerSecond,
    unit: "game min/s",
    threshold: "> 1",
    ok: summary.gameMinutesPerSecond > 1,
    note: `${summary.duration} of match in ${summary.wallSeconds.toFixed(1)} s`,
  });
}

// ---- 2. the server in real time -------------------------------------------------------------------------------
{
  const seconds = Number(option("seconds", "5"));
  let match: LiveMatch | null = null;
  const server = await startServer({ port: 0, log: () => {}, hooks: { matchStart: (_room, m) => (match = m) } });
  const ws = new WebSocket(server.wsUrl);
  const decoder = new ViewDecoder();
  const views: { tick: number; at: number }[] = [];
  let started = false;
  try {
    await new Promise<void>((resolve, reject) => {
      ws.on("open", () => resolve());
      ws.on("error", reject);
    });
    const send = (m: object): void => ws.send(JSON.stringify(m));
    ws.on("message", (data: unknown) => {
      const msg = JSON.parse(String(data)) as ServerMessage;
      if (msg.t === "welcome") send({ t: "create", mode: "4v4", map: "district" });
      else if (msg.t === "room" && msg.room.state === "lobby" && !started) {
        started = true;
        send({ t: "start" });
      } else if (msg.t === "start") {
        send({ t: "ready" });
      } else if (msg.t === "view") {
        const v = decoder.apply(msg as ViewMessage);
        if (v) views.push({ tick: v.tick, at: performance.now() });
      }
    });
    send({ t: "hello", v: PROTOCOL_VERSION, name: "Perf" });
    const deadline = performance.now() + 30000;
    while (views.length < 2 && performance.now() < deadline) await new Promise((r) => setTimeout(r, 20));
    if (views.length < 2) throw new Error("the match did not start within 30 s");
    // One second to settle (bots, first purchases), then the measured span.
    await new Promise((r) => setTimeout(r, 1000));
    const live = match as LiveMatch | null;
    const resetsBefore = live?.stats.lateResets ?? 0;
    const from = views.length;
    const t0 = performance.now();
    const tick0 = live?.world.tick ?? 0;
    await new Promise((r) => setTimeout(r, seconds * 1000));
    const span = (performance.now() - t0) / 1000;
    const ticks = (live?.world.tick ?? 0) - tick0;
    const seen = views.slice(from);
    const tickRate = ticks / span;
    const viewRate = seen.length / span;
    row({ measure: `server ticks per second (${seconds} s)`, value: tickRate, unit: "ticks/s", threshold: "30 ± 3", ok: Math.abs(tickRate - 30) < 3 });
    row({ measure: `server views per second (${seconds} s)`, value: viewRate, unit: "views/s", threshold: "10 ± 1.5", ok: Math.abs(viewRate - 10) < 1.5 });
    const offBoundary = seen.filter((v) => v.tick % 3 !== 0).length;
    const gaps = seen.slice(1).filter((v, i) => v.tick - seen[i].tick !== 3).length;
    row({ measure: "views off a window boundary or skipped", value: offBoundary + gaps, unit: "", threshold: "0", ok: offBoundary + gaps === 0 });
    const resets = (live?.stats.lateResets ?? 0) - resetsBefore;
    row({ measure: "backlogs dropped (late resets)", value: resets, unit: "", threshold: "0", ok: resets === 0 });
    if (live) {
      const s = live.stats;
      row({ measure: "boundary work, mean per window", value: s.boundaryMsTotal / Math.max(1, s.windows), unit: "ms", threshold: "< 33 (one tick)", ok: s.boundaryMsTotal / Math.max(1, s.windows) < 33, note: `max ${s.boundaryMsMax.toFixed(1)} ms` });
    }
  } finally {
    ws.close();
    await server.close();
  }
}

// ---- 3. 24-Program shop catalogue, deepest valid build, findStep, and quoteBuild latency (invariant k) -------
{
  const content = loadContent("district", "4v4");
  const ctx = createContext(content.map, content.balance, content.mode, content.pricing);
  const world = createWorld(ctx, 1);
  world.players[0].credits = 10_000_000;
  const starter24 = { augments: { weapon: 5, compute: 5, integrity: 5 }, programs: DEFAULT_CATALOGUE.programs.slice(0, 24).map((e) => e.def) };
  // Warm up JIT twice, then measure.
  buildCatalogue(ctx.pricing, starter24, DEFAULT_CATALOGUE);
  buildCatalogue(ctx.pricing, starter24, DEFAULT_CATALOGUE);
  const tCat = performance.now();
  const cat = buildCatalogue(ctx.pricing, starter24, DEFAULT_CATALOGUE);
  const catMs = performance.now() - tCat;
  row({ measure: "catalogue build (24 Programs)", value: catMs, unit: "ms", threshold: "< 250", ok: catMs < 250, note: `${cat.steps.length} steps` });

  // Fill the build-wide scaling budget, counting the scaling already present on the starter Programs.
  const deepestBuild = {
    augments: { weapon: 8, compute: 8, integrity: 8, plating: 4, firewall: 4, rechargeHaste: 4, lifesteal: 4, mobility: 4 },
    programs: starter24.programs.slice(),
  };
  for (;;) {
    const validated = normaliseBuild(ctx.rules, deepestBuild);
    if ("reason" in validated) throw new Error(`Invalid perf fixture: ${validated.reason} ${validated.errors.join(", ")}`);
    const scaleParts = validated.programs.reduce((sum, program) => sum + countProgramScaleParts(program.nodes), 0);
    if (scaleParts === MAX_BUILD_SCALE_PARTS) break;
    const scaling = buildCatalogue(ctx.pricing, deepestBuild, DEFAULT_CATALOGUE).steps.find(s =>
      s.kind === "scaling" && s.direction === "up" && s.before === "0");
    if (!scaling?.build.programs) throw new Error("Cannot fill the scaling budget in the perf fixture");
    deepestBuild.programs = scaling.build.programs;
  }
  const tDeep = performance.now();
  const deepCat = buildCatalogue(ctx.pricing, deepestBuild, DEFAULT_CATALOGUE);
  const deepMs = performance.now() - tDeep;
  row({ measure: "catalogue build (deepest valid 24)", value: deepMs, unit: "ms", threshold: "< 300", ok: deepCat.steps.length > 0 && deepMs < 300, note: `${deepCat.steps.length} steps` });

  const tStep = performance.now();
  const st = findStep(ctx.pricing, deepestBuild, "stat:weapon:up", DEFAULT_CATALOGUE);
  const stepMs = performance.now() - tStep;
  row({ measure: "catalogue findStep (24 Programs)", value: stepMs, unit: "ms", threshold: "< 15", ok: st !== null && stepMs < 15 });

  const tQuote = performance.now();
  const q = quoteBuild(ctx, world, 0, deepestBuild);
  const quoteMs = performance.now() - tQuote;
  row({ measure: "quoteBuild (24 Programs)", value: quoteMs, unit: "ms", threshold: "< 15", ok: q.ok && quoteMs < 15, note: q.ok ? undefined : [q.reason, ...q.errors].join(", ") });
}

// ---- 4. the league CLI's --help -------------------------------------------------------------------------------
{
  const t0 = performance.now();
  const r = spawnSync(process.execPath, [join(repo, "packages/league/src/cli/scripts.ts"), "--help"], { encoding: "utf8" });
  const s = (performance.now() - t0) / 1000;
  row({ measure: "league scripts.ts --help", value: s, unit: "s", threshold: "< 10", ok: r.status === 0 && s < 10 });
}

console.log("");
const quiet = load0 <= cores / 4;
const failed = rows.filter((r) => !r.ok);
if (!quiet) console.log(`The machine was not quiet (load ${load0.toFixed(1)} on ${cores} cores, more than a quarter): these numbers do not count.`);
console.log(failed.length === 0 ? "perf: every threshold held" : `perf: ${failed.length} threshold(s) missed: ${failed.map((r) => r.measure).join("; ")}`);
const out = option("json", "");
if (out) writeFileSync(out, JSON.stringify({ node: process.version, cores, loadAtStart: load0, quiet, rows }, null, 2) + "\n");
process.exitCode = failed.length === 0 ? 0 : 1;
