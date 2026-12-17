// npm run batch -- --map district --mode 4v4 --seeds 1-10 [--min 15 --max 35] [--verify]
// Plays one match per seed and prints a table. --verify plays every log again and compares all hashes.
// Exit code: 0 every match ended inside the target range, 2 otherwise, 1 error.
import { intOption, parseArgs, seedList } from "../args.ts";
import { loadContent } from "../content.ts";
import type { BotSpec } from "../match.ts";
import { runMatch } from "../match.ts";
import { replayMatch } from "../replay.ts";

function rosterOf(defaults: BotSpec[], spec: string | undefined): BotSpec[] | undefined {
  if (spec === undefined) return undefined;
  const types = spec.split(",");
  return defaults.map((d, i) => ({ type: types[i % types.length], lane: d.lane }));
}

function main(): number {
  const args = parseArgs(process.argv.slice(2));
  const mapId = args.options.map ?? "district";
  const modeId = args.options.mode ?? (mapId === "district" ? "4v4" : "1v1");
  const seeds = seedList(args.options.seeds ?? "1-10");
  const minMinutes = intOption(args, "min", mapId === "district" ? 15 : 8);
  const maxMinutes = intOption(args, "max", mapId === "district" ? 35 : 20);
  const verify = args.options.verify !== undefined;
  const content = loadContent(mapId, modeId);
  // --a and --b name the bots of each team, one per seat (or one for all seats), on the lanes of the mode's
  // default roster: --a poke,burst,onhit,tank --b assassin,zone,dodger,augments
  const roster = rosterOf(content.mode.defaultBots ?? [], args.options.a);
  const rosterB = rosterOf(content.mode.defaultBots ?? [], args.options.b);
  let bad = 0;
  let gameSeconds = 0;
  let wallSeconds = 0;
  console.log(`${mapId} ${modeId}, target ${minMinutes} to ${maxMinutes} minutes`);
  if (roster || rosterB) console.log(`team A: ${(roster ?? content.mode.defaultBots ?? []).map((b) => b.type).join(", ")}; team B: ${(rosterB ?? roster ?? content.mode.defaultBots ?? []).map((b) => b.type).join(", ")}`);
  console.log("seed  time   winner  kills A:B  nodes A:B  gates A:B  game min/s  notes");
  for (const seed of seeds) {
    const { log, summary } = runMatch(content, { seed, roster, rosterB });
    gameSeconds += summary.durationSeconds;
    wallSeconds += summary.wallSeconds;
    const notes: string[] = [];
    const minutes = summary.durationSeconds / 60;
    if (!summary.finished) notes.push("ABORTED at the safety limit");
    else if (minutes < minMinutes) notes.push("shorter than target");
    else if (minutes > maxMinutes) notes.push("longer than target");
    if (summary.winner === "draw") notes.push("draw");
    if (verify) {
      const r = replayMatch(content, log);
      notes.push(r.ok ? "replay identical" : "REPLAY DIVERGED: " + r.problems.join("; "));
      if (!r.ok) bad++;
    }
    if (!summary.finished || minutes < minMinutes || minutes > maxMinutes) bad++;
    const sum = (team: string, key: "kills"): number =>
      summary.players.filter((p) => p.team === team).reduce((n, p) => n + p[key], 0);
    // Structures a team has destroyed belong to the other team.
    const lost = (team: string, change: string): number =>
      summary.structures.filter((e) => e.structure.startsWith(team + ".") && e.change === change && !e.structure.endsWith(".core")).length;
    console.log(
      [
        String(seed).padStart(4),
        summary.duration.padStart(6),
        (summary.winner ?? "-").padStart(7),
        `${sum("A", "kills")}:${sum("B", "kills")}`.padStart(10),
        `${lost("B", "destroyed")}:${lost("A", "destroyed")}`.padStart(10),
        `${lost("B", "down")}:${lost("A", "down")}`.padStart(10),
        summary.gameMinutesPerSecond.toFixed(1).padStart(11),
        " " + notes.join(", "),
      ].join(" "),
    );
  }
  const speed = wallSeconds > 0 ? gameSeconds / 60 / wallSeconds : 0;
  console.log(`${seeds.length} matches, ${(gameSeconds / 60).toFixed(1)} game minutes in ${wallSeconds.toFixed(1)} s: ${speed.toFixed(1)} game minutes per second (${(speed * 60).toFixed(0)} times real time)`);
  console.log(bad === 0 ? "all matches ended inside the target range" : `${bad} of ${seeds.length} matches outside the target or failed`);
  return bad === 0 ? 0 : 2;
}

try {
  process.exitCode = main();
} catch (err) {
  console.error(err instanceof Error ? (err.stack ?? err.message) : String(err));
  process.exitCode = 1;
}
