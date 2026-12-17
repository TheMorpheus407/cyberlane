// What a recorded set reached, measured: writes port/oracle/sets/<set>.coverage.md from the raw coverage the
// recorder left beside the recordings (<name>.result.json, <name>.functions.json).
//
//   node port/oracle/coverage.ts --set first [--out DIR]
//
// Every list has two halves: what at least one match reached, and what no match reached. The second half is the
// part of the game the recordings say nothing about; the translated tests have to carry it.
import { readdirSync, readFileSync, statSync, writeFileSync } from "node:fs";
import { join } from "node:path";
import { REPO } from "./lib/core.ts";
import type { Coverage, MatchRecord, MatchSpec } from "./lib/match.ts";
import { catalogueIds, exampleIds } from "./lib/players.ts";
import type { FunctionCoverage } from "./record.ts";

function arg(name: string): string | null {
  const i = process.argv.indexOf("--" + name);
  return i >= 0 && i + 1 < process.argv.length ? process.argv[i + 1] : null;
}

const setName = arg("set") ?? "first";
const outDir = arg("out") ?? join(REPO, "port", "oracle", "out", setName);
const set = JSON.parse(readFileSync(join(REPO, "port", "oracle", "sets", setName + ".json"), "utf8")) as { matches: MatchSpec[] };
const sim = await import("@cyberlane/sim");

type Counts = Record<string, number>;
const total: Record<string, Counts> = {};
const where: Record<string, Record<string, string[]>> = {};
const records: MatchRecord[] = [];
const functions: Record<string, { functions: number; missedEverywhere: Set<string> | null }> = {};

for (const spec of set.matches) {
  const rec = JSON.parse(readFileSync(join(outDir, spec.name + ".result.json"), "utf8")) as MatchRecord;
  records.push(rec);
  const cov = rec.coverage as Coverage;
  for (const table of Object.keys(cov) as (keyof Coverage)[]) {
    if (table === "commandsBySeat") continue;
    const counts = cov[table] as Counts;
    total[table] ??= {};
    where[table] ??= {};
    for (const key of Object.keys(counts)) {
      total[table][key] = (total[table][key] ?? 0) + counts[key];
      (where[table][key] ??= []).push(spec.name);
    }
  }
  const fn = JSON.parse(readFileSync(join(outDir, spec.name + ".functions.json"), "utf8")) as FunctionCoverage;
  for (const file of Object.keys(fn)) {
    const entry = (functions[file] ??= { functions: fn[file].functions, missedEverywhere: null });
    const missed = new Set(fn[file].missed);
    entry.missedEverywhere = entry.missedEverywhere === null ? missed : new Set([...entry.missedEverywhere].filter((n) => missed.has(n)));
  }
}

const lines: string[] = [];
const p = (text = ""): void => {
  lines.push(text);
};
const list = (items: string[]): string => (items.length === 0 ? "none" : items.map((i) => "`" + i + "`").join(", "));
const seen = (table: string): string[] => Object.keys(total[table] ?? {}).sort();
const split = (table: string, all: string[]): { reached: string[]; missed: string[] } => {
  const have = new Set(seen(table));
  return { reached: all.filter((a) => have.has(a)), missed: all.filter((a) => !have.has(a)) };
};

/** Every string a pattern captures in the rules core's sources. */
function inSources(pattern: RegExp, only?: RegExp): string[] {
  const out = new Set<string>();
  const visit = (dir: string): void => {
    for (const name of readdirSync(dir)) {
      const path = join(dir, name);
      if (statSync(path).isDirectory()) visit(path);
      else if (name.endsWith(".ts") && (!only || only.test(path))) for (const m of readFileSync(path, "utf8").matchAll(pattern)) out.add(m[1]);
    }
  };
  visit(join(REPO, "packages", "sim", "src"));
  return [...out].sort();
}

p(`# What the set "${setName}" reached`);
p();
p(`Written by \`node port/oracle/coverage.ts --set ${setName}\` from the recordings of \`port/oracle/sets/${setName}.json\`; do not edit. A match reaches a thing when it happened in that match at least once. What no match reached is listed too: the recordings say nothing about it.`);
p();
p("## The matches");
p();
p("| Match | Ticks | Game time | End | Commands | Events | Why it is in the set |");
p("| --- | ---: | ---: | --- | ---: | ---: | --- |");
for (let i = 0; i < records.length; i++) {
  const r = records[i];
  const c = r.coverage as Coverage;
  const sum = (t: Counts): number => Object.values(t).reduce((a, b) => a + b, 0);
  const s = Math.floor(r.ticks / 30);
  p(`| \`${r.name}\` | ${r.ticks} | ${Math.floor(s / 60)}:${String(s % 60).padStart(2, "0")} | ${r.winner ? "winner " + r.winner : "stopped by the limit"} | ${sum(c.commands)} | ${sum(c.simEvents)} | ${set.matches[i].why ?? ""} |`);
}
p();
p(`Together: ${records.reduce((a, r) => a + r.ticks, 0)} ticks, ${records.reduce((a, r) => a + r.windows, 0)} windows.`);
p();

p("## Systems: functions of the game's sources that ran");
p();
p("From V8's function coverage of every recording process. A function counts as reached when any match entered it. Files of `packages/sim/src` first; the bots and the script host follow because the same recordings check them.");
p();
for (const pkg of ["sim", "botclient", "script-host", "protocol"]) {
  const files = Object.keys(functions)
    .filter((f) => f.startsWith(`packages/${pkg}/src/`))
    .sort();
  if (files.length === 0) continue;
  let all = 0;
  let missed = 0;
  for (const f of files) {
    all += functions[f].functions;
    missed += (functions[f].missedEverywhere as Set<string>).size;
  }
  p(`### packages/${pkg}/src: ${all - missed} of ${all} named functions reached (${((100 * (all - missed)) / Math.max(1, all)).toFixed(1)}%), in ${files.length} files`);
  p();
  p("| File | Reached | Never entered |");
  p("| --- | ---: | --- |");
  for (const f of files) {
    const m = [...(functions[f].missedEverywhere as Set<string>)].sort();
    p(`| \`${f.slice(`packages/${pkg}/src/`.length)}\` | ${functions[f].functions - m.length}/${functions[f].functions} | ${m.length === 0 ? "" : m.map((n) => "`" + n + "`").join(", ")} |`);
  }
  p();
}
// Files of the rules core that no recording process even loaded.
const loaded = new Set(Object.keys(functions));
const simFiles: string[] = [];
const visit = (dir: string): void => {
  for (const name of readdirSync(dir).sort()) {
    const path = join(dir, name);
    if (statSync(path).isDirectory()) visit(path);
    else if (name.endsWith(".ts")) simFiles.push(path.slice(REPO.length + 1));
  }
};
visit(join(REPO, "packages", "sim", "src"));
p(`Files of \`packages/sim/src\` with no function entered in any match: ${list(simFiles.filter((f) => !loaded.has(f) || (functions[f].functions > 0 && (functions[f].missedEverywhere as Set<string>).size === functions[f].functions)).map((f) => f.slice("packages/sim/src/".length)))}. (Files that hold only types have no functions and are not listed.)`);
p();

p("## Programs");
p();
const programIds = [...new Set(catalogueIds().concat(exampleIds().map((id) => id.split(":")[2])))];
const owned = split("programsOwned", programIds);
const cast = split("casts", programIds);
p(`The catalogue (\`content/catalogue.json\`) and the examples (\`content/programs/examples\`) hold ${programIds.length} Programs by id. Bought in a match: ${owned.reached.length}. Cast by command in a match: ${cast.reached.length} (a passive Program is never cast; it works by owning it).`);
p();
p(`- **Never bought:** ${list(owned.missed)}`);
p(`- **Bought but never cast by command:** ${list(owned.reached.filter((id) => !cast.reached.includes(id)))}`);
p(`- Other Programs that were cast (the builds of the bots and scripts, the Uplink, Programs granted by buffs): ${list(seen("casts").filter((id) => !programIds.includes(id)))}`);
p();
const blocks = Object.keys(sim.BLOCKS).sort();
const blocksOwned = split("blocksOwned", blocks);
const blocksCast = split("blocksCast", blocks);
p(`### Blocks`);
p();
p(`The register (\`BLOCKS\`) has ${blocks.length} blocks. In a Program somebody owned: ${blocksOwned.reached.length}. In a Program somebody cast: ${blocksCast.reached.length}.`);
p();
p(`- **In no owned Program:** ${list(blocksOwned.missed)}`);
p(`- **Owned but in no Program that was cast:** ${list(blocksOwned.reached.filter((b) => !blocksCast.reached.includes(b)))}`);
p();
p(`What the Programs left in the world, by kind: objects ${list(seen("objects"))}; statuses ${list(seen("statuses"))}.`);
p();

p("## The shop");
p();
const kinds = ["stat", "param", "mode", "scaling", "proc", "blockAdd", "blockRemove", "programAdd", "programRemove", "shape", "activation", "hitRule", "sourceAdd", "conditionWrap"];
const stepKeys = kinds.flatMap((k) => [`${k}:up`, `${k}:down`]);
const steps = split("shopSteps", stepKeys);
p(`A shop step has one of ${kinds.length} kinds and a direction. Taken by a shopper: ${steps.reached.map((k) => `\`${k}\` ${total.shopSteps[k]}`).join(", ") || "none"}.`);
p();
p(`- **Kind and direction never taken:** ${list(steps.missed)} (a kind the catalogue never offered in that direction for the builds the shoppers held is in this list too)`);
p(`- Different steps taken (kind, direction, block, field): ${seen("shopFields").length}.`);
p(`- Quotes answered: ${seen("quotes").map((k) => `\`${k}\` ${total.quotes[k]}`).join(", ") || "none"}. Purchases: ${total.simEvents?.purchase ?? 0}.`);
p(`- Sent to be refused by the shoppers: ${seen("shopRefusalsSent").length} kinds, ${Object.values(total.shopRefusalsSent ?? {}).reduce((a, b) => a + b, 0)} times.`);
p();
p("### Refusals");
p();
p(`Every refusal a seat was told (command and reason): ${seen("refusals").map((k) => `\`${k}\` ${total.refusals[k]}`).join(", ") || "none"}.`);
p();
const reasonWords = [
  ...new Set([
    ...inSources(/bad\("([A-Za-z]+)"/g),
    ...inSources(/reason: "([A-Za-z]+)"/g, /systems\/(commands|transaction)\.ts$/),
    ...inSources(/reject\(world, env, "([A-Za-z]+)"\)/g),
    ...inSources(/return "([A-Za-z]+)";/g, /(programs\/casting|systems\/targeting)\.ts$/),
  ]),
].sort();
const reasonsSeen = new Set(seen("refusals").map((k) => k.split(":")[1]).concat(seen("quotes")));
p(`- **Reason words in the sources that no seat was told:** ${list(reasonWords.filter((w) => !reasonsSeen.has(w)))} (found by pattern in commands.ts, transaction.ts, casting.ts and targeting.ts; a word in this list may also be one that is never sent to a seat)`);
p(`- Ends of a cast: ${seen("castEnded").map((k) => `\`${k}\` ${total.castEnded[k]}`).join(", ") || "none"}.`);
p();

p("## Commands and events");
p();
const commandTypes = ["move", "stop", "attack", "attackMove", "cast", "cancel", "quote", "commit"];
const commands = split("commands", commandTypes);
p(`- Commands sent: ${seen("commands").map((k) => `\`${k}\` ${total.commands[k]}`).join(", ")}. **Types never sent:** ${list(commands.missed)}.`);
const simEventTypes = ["damage", "kill", "lastHit", "structure", "wave", "camp", "pickup", "buff", "objective", "purchase", "cast", "matchEnd"];
const simEvents = split("simEvents", simEventTypes);
p(`- Authoritative events: ${seen("simEvents").map((k) => `\`${k}\` ${total.simEvents[k]}`).join(", ")}. **Types never recorded:** ${list(simEvents.missed)}.`);
// Every event type the unions of systems/events.ts declare, less those only the authoritative record has.
const eventsSource = readFileSync(join(REPO, "packages", "sim", "src", "systems", "events.ts"), "utf8");
const declared = [...new Set([...eventsSource.slice(0, eventsSource.indexOf("export function")).matchAll(/type: "([A-Za-z]+)"/g)].map((m) => m[1]))];
const viewEventTypes = declared.filter((t) => !["camp", "buff"].includes(t));
const viewEvents = split("viewEvents", viewEventTypes);
p(`- Events in views: ${seen("viewEvents").map((k) => `\`${k}\` ${total.viewEvents[k]}`).join(", ")}. **Types never seen by a seat:** ${list(viewEvents.missed)}.`);
p(`- Structures: ${seen("structureChanges").map((k) => `\`${k}\` ${total.structureChanges[k]}`).join(", ")}. Objectives: ${seen("objectiveChanges").map((k) => `\`${k}\` ${total.objectiveChanges[k]}`).join(", ") || "none"}. Buffs: ${seen("buffs").map((k) => `\`${k}\` ${total.buffs[k]}`).join(", ") || "none"}.`);
p(`- Damage by source and type: ${seen("damageSources").map((k) => `\`${k}\` ${total.damageSources[k]}`).join(", ")}.`);
p(`- Kinds of entity that stood in a world: ${list(seen("entities"))}.`);
p();

p("## Players");
p();
p("| Match | Seat | Player | Commands it sent |");
p("| --- | ---: | --- | --- |");
for (let i = 0; i < records.length; i++) {
  const c = records[i].coverage as Coverage;
  const roster = (set.matches[i].roster ?? []).concat(set.matches[i].rosterB ?? set.matches[i].roster ?? []);
  for (let seat = 0; seat < c.commandsBySeat.length; seat++) {
    const spec = roster[seat];
    const who = spec ? spec.type + (spec.programs ? " " + spec.programs.join("+") : "") + (spec.pilot ? " beside " + spec.pilot : "") + (spec.role ? " (" + spec.role + ")" : "") : "(the mode's default bot)";
    const sent = Object.keys(c.commandsBySeat[seat])
      .sort()
      .map((k) => `${k} ${c.commandsBySeat[seat][k]}`)
      .join(", ");
    p(`| \`${records[i].name}\` | ${seat} | ${who} | ${sent || "**nothing**"} |`);
  }
}
p();

const file = join(REPO, "port", "oracle", "sets", setName + ".coverage.md");
writeFileSync(file, lines.join("\n"));
process.stdout.write(`${file}: ${lines.length} lines\n`);
