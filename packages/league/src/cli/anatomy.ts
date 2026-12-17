// node packages/league/src/cli/anatomy.ts --a <type> --b <type> [--map backstreet] [--seeds 1-10] [--in builds.json]
//
// Where a lead comes from: plays two bot types against each other (sides swapped) with telemetry and prints, per
// side and match, who dealt the damage to structures (basic attacks of Operatives, Programs, Drones), who killed
// the Drones, how long Drones and Operatives stood at enemy structures, last hits, Credits and deaths. Bot types
// are those of scripts.ts (--help there). Matches run one after the other in this process.
// Rule variants: CYBERLANE_BALANCE in the environment (see content.ts). Exit code: 0 done, 1 error.
import { readFileSync, writeFileSync } from "node:fs";
import type { BuildSpec } from "@cyberlane/botclient";
import { parseArgs, seedList } from "../args.ts";
import { loadContent } from "../content.ts";
import type { BuildBook } from "../scripts.ts";
import { runScriptMatch, teamOf } from "../scripts.ts";
import { DAMAGE_SOURCES } from "../telemetry.ts";

interface Side {
  matches: number;
  wins: number;
  structure: Record<string, number>;
  drone: Record<string, number>;
  operative: Record<string, number>;
  droneSeconds: number;
  droneSecondsAtStructure: number;
  operativeSecondsAtStructure: number;
  operativeSecondsCovered: number;
  lastHits: number;
  earned: number;
  deaths: number;
  kills: number;
  casts: number;
  structuresTaken: number;
}

function side(): Side {
  const zero = (): Record<string, number> => Object.fromEntries(DAMAGE_SOURCES.map((s) => [s, 0]));
  return { matches: 0, wins: 0, structure: zero(), drone: zero(), operative: zero(), droneSeconds: 0, droneSecondsAtStructure: 0, operativeSecondsAtStructure: 0, operativeSecondsCovered: 0, lastHits: 0, earned: 0, deaths: 0, kills: 0, casts: 0, structuresTaken: 0 };
}

async function main(): Promise<number> {
  const args = parseArgs(process.argv.slice(2));
  const a = args.options.a;
  const b = args.options.b;
  if (!a || !b) throw new Error("anatomy needs --a and --b (bot types as in scripts.ts --help)");
  const mapId = args.options.map ?? "backstreet";
  const modeId = args.options.mode ?? (mapId === "district" ? "4v4" : "1v1");
  const seeds = seedList(args.options.seeds ?? "1-5");
  const book: BuildBook = {};
  if (args.options.in) {
    const raw = JSON.parse(readFileSync(args.options.in, "utf8")) as unknown;
    const teams = Array.isArray(raw) ? (raw as { name: string; build?: BuildSpec }[]) : Array.isArray((raw as { strong?: unknown }).strong) ? (raw as { strong: { name: string; build?: BuildSpec }[] }).strong : Object.keys(raw as BuildBook).map((name) => ({ name, build: (raw as BuildBook)[name] }));
    for (const t of teams) if (t.build) book[t.name] = t.build;
  }
  const content = loadContent(mapId, modeId);
  const sides: Record<string, Side> = { [a]: side(), [b]: side() };
  let minutes = 0;
  let matches = 0;
  for (const seed of seeds) {
    for (const swapped of [false, true]) {
      const first = swapped ? b : a;
      const second = swapped ? a : b;
      const { summary } = await runScriptMatch(content, { seed, roster: teamOf(content, first, book), rosterB: teamOf(content, second, book), maxMinutes: 60, telemetry: true, keepLog: false });
      matches++;
      minutes += summary.durationSeconds / 60;
      for (const team of [0, 1]) {
        const s = sides[team === 0 ? first : second];
        const t = (summary.teamTelemetry ?? [])[team];
        s.matches++;
        if (summary.winner === (team === 0 ? "A" : "B")) s.wins++;
        for (const src of DAMAGE_SOURCES) {
          s.structure[src] += t.structureDamage[src];
          s.drone[src] += t.droneDamage[src];
          s.operative[src] += t.operativeDamage[src];
        }
        s.droneSeconds += t.droneSeconds;
        s.droneSecondsAtStructure += t.droneSecondsAtStructure;
        s.operativeSecondsAtStructure += t.operativeSecondsAtStructure;
        s.operativeSecondsCovered += t.operativeSecondsCovered;
        for (const p of summary.players) {
          if (p.team !== (team === 0 ? "A" : "B")) continue;
          s.lastHits += p.lastHits;
          s.earned += p.creditsEarned;
          s.deaths += p.deaths;
          s.kills += p.kills;
          s.casts += p.casts;
        }
        s.structuresTaken += summary.structures.filter((e) => e.change !== "restored" && e.structure.startsWith(team === 0 ? "B" : "A")).length;
      }
    }
  }
  const lines: string[] = [];
  lines.push(`${mapId} ${modeId}: ${a} against ${b}, ${matches} matches (seeds ${args.options.seeds ?? "1-5"}, sides swapped), ${(minutes / matches).toFixed(1)} minutes on average. Per match and team:`);
  const row = (label: string, f: (s: Side) => string): void => {
    lines.push(`  ${label.padEnd(58)} ${f(sides[a]).padStart(16)} ${f(sides[b]).padStart(16)}`);
  };
  lines.push(`  ${"".padEnd(58)} ${a.slice(0, 16).padStart(16)} ${b.slice(0, 16).padStart(16)}`);
  const per = (v: number, s: Side): string => (v / s.matches).toFixed(0);
  row("wins", (s) => `${s.wins} of ${s.matches}`);
  row("damage to structures: basic attacks of Operatives", (s) => per(s.structure.attack, s));
  row("damage to structures: Programs", (s) => per(s.structure.program, s));
  row("damage to structures: Drones", (s) => per(s.structure.drone, s));
  row("structures taken (Nodes, Gates, the Core)", (s) => (s.structuresTaken / s.matches).toFixed(1));
  row("damage to enemy Drones: basic attacks of Operatives", (s) => per(s.drone.attack, s));
  row("damage to enemy Drones: Programs", (s) => per(s.drone.program, s));
  row("damage to enemy Drones: own Drones", (s) => per(s.drone.drone, s));
  row("damage to enemy Drones: own structures", (s) => per(s.drone.structure, s));
  row("damage to enemy Operatives: basic attacks", (s) => per(s.operative.attack, s));
  row("damage to enemy Operatives: Programs", (s) => per(s.operative.program, s));
  row("damage to enemy Operatives: Drones", (s) => per(s.operative.drone, s));
  row("damage to enemy Operatives: structures", (s) => per(s.operative.structure, s));
  row("Drone seconds lived", (s) => per(s.droneSeconds, s));
  row("Drone seconds in range of an enemy structure", (s) => per(s.droneSecondsAtStructure, s));
  row("Operative seconds in range of an enemy structure", (s) => per(s.operativeSecondsAtStructure, s));
  row("  of those with two or more own Drones there", (s) => per(s.operativeSecondsCovered, s));
  row("last hits", (s) => per(s.lastHits, s));
  row("Credits earned", (s) => per(s.earned, s));
  row("kills", (s) => (s.kills / s.matches).toFixed(1));
  row("deaths", (s) => (s.deaths / s.matches).toFixed(1));
  row("casts", (s) => per(s.casts, s));
  console.log(lines.join("\n"));
  if (args.options.out) writeFileSync(args.options.out, JSON.stringify({ map: mapId, mode: modeId, a, b, matches, minutes: minutes / matches, sides }, null, 1) + "\n");
  return 0;
}

main().then(
  (code) => {
    process.exitCode = code;
  },
  (err: unknown) => {
    console.error(err instanceof Error ? (err.stack ?? err.message) : String(err));
    process.exitCode = 1;
  },
);
