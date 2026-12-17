// The generic script package (content/scripts/bot-generic with common/generic.lua): its reading of a Program
// agrees with the TypeScript original (packages/botclient/src/analyse.ts), it plays a build it is handed, builds
// come from a book, the jungle seat of a District team plays the jungle, the probes of probes.ts are legal
// builds, and the example bots' casting on the way home is a habit the variant "noflee" switches off.
import assert from "node:assert/strict";
import { readFileSync } from "node:fs";
import { dirname, join } from "node:path";
import { test } from "node:test";
import { fileURLToPath } from "node:url";
import type { BuildSpec, OwnerStats, Play } from "@cyberlane/botclient";
import { BUILDS, analyse } from "@cyberlane/botclient";
import { createScriptHost } from "@cyberlane/script-host";
import { loadScript } from "@cyberlane/script-host/node";
import type { CompiledProgram, ProgramDef } from "@cyberlane/sim";
import { createContext, teamName } from "@cyberlane/sim";
import { loadContent } from "../src/content.ts";
import { serialiseLog } from "../src/log.ts";
import { PROBE_PROGRAMS, probeBook, twinOf } from "../src/probes.ts";
import { replayMatch } from "../src/replay.ts";
import type { BuildBook } from "../src/scripts.ts";
import { buildOf, haltLines, runScriptMatch, teamOf } from "../src/scripts.ts";
import { previewFor } from "../src/search/setup.ts";

const ROOT = join(dirname(fileURLToPath(import.meta.url)), "..", "..", "..");
/** Where every Operative holds the Uplink without buying it (content/balance.json, innateUplink), no build buys one. */
const INNATE = loadContent("backstreet", "1v1").balance.innateUplink?.enabled === true;

// ---- 1. the Lua reading of a Program against the TypeScript one ------------------------------------------------

/** The fields both readings have and that must agree. */
const FIELDS = [
  "id", "kind", "aim", "castRange", "castClasses", "windup", "channel", "bandwidth", "energy", "integrity", "credits",
  "maxCharges", "shape", "reach", "radius", "width", "speed", "delay", "affects", "multi", "damage", "stun", "root",
  "slow", "push", "pull", "rider", "needsLow", "heal", "shield", "attackBuff", "statBuff", "haste", "ally", "move",
  "moveDistance", "blink", "teleport", "hostile",
] as const;
/** Lists compared as sets. */
const SETS = new Set<string>(["castClasses", "affects"]);

const STATS: OwnerStats[] = [
  { weaponPower: 50, compute: 0, maxIntegrity: 600 },
  { weaponPower: 95, compute: 80, maxIntegrity: 1200 },
];

/** Two Programs per host: each prints one line per field and stat set, and a window takes 200 lines at most. */
const PER_HOST = 2;

/** A field's value as text: lists sorted and joined, numbers as they are, everything else through String. */
function textOf(v: unknown): string {
  if (Array.isArray(v)) return v.map(String).sort().join(",");
  return String(v);
}

function agree(field: string, ts: string, lua: string): boolean {
  if (ts === lua) return true;
  if (SETS.has(field)) return false;
  const a = Number(ts);
  const b = Number(lua);
  return ts !== "" && lua !== "" && Number.isFinite(a) && Number.isFinite(b) && Math.abs(a - b) <= 1e-6;
}

const PROBE_MAIN = `
local cl = require("cyberlane")
local generic = require("common.generic")
local params = cl.init.params
local fields = {}
for _, f in ipairs(params.fields) do fields[#fields + 1] = f end
for pi, def in ipairs(params.defs) do
  for si, stats in ipairs(params.stats) do
    local p = generic.analyse(def, stats)
    for _, f in ipairs(fields) do
      local v = p[f]
      local text
      if type(v) == "table" then
        local parts = {}
        for _, c in ipairs(v) do parts[#parts + 1] = tostring(c) end
        table.sort(parts)
        text = table.concat(parts, ",")
      elseif math.type(v) == "float" then
        text = string.format("%.17g", v)
      else
        text = tostring(v)
      end
      print(pi .. " " .. si .. " " .. f .. " " .. text)
    end
  end
end
print("done")
`;

/** Every Program of the registered builds and of the probes, once per distinct definition, with a label. */
function programsToCompare(): { label: string; def: ProgramDef }[] {
  const out: { label: string; def: ProgramDef }[] = [];
  const seen = new Set<string>();
  const add = (label: string, def: ProgramDef): void => {
    const key = JSON.stringify(def);
    if (seen.has(key)) return;
    seen.add(key);
    out.push({ label, def });
  };
  for (const name of Object.keys(BUILDS)) {
    for (const step of BUILDS[name].opening) if ("program" in step) add(`${name}/${step.program.id}`, step.program);
  }
  for (const name of Object.keys(PROBE_PROGRAMS)) add(`probe ${name}`, PROBE_PROGRAMS[name]);
  return out;
}

/** The Lua readings of a few compiled Programs: per Program, per stat set, field to text. */
async function luaReadings(defs: ProgramDef[]): Promise<Record<string, string>[][]> {
  const content = loadContent("backstreet", "1v1");
  const ctx = createContext(content.map, content.balance, content.mode, content.pricing);
  const pkg = loadScript("bot-generic");
  const probe = { manifest: { ...pkg.manifest, name: "probe" }, files: { ...pkg.files, "main.lua": PROBE_MAIN } };
  const log: string[] = [];
  const host = await createScriptHost({
    package: probe,
    params: { defs, stats: STATS, fields: FIELDS.slice() },
    init: { seat: 0, team: teamName(0), slot: 0, teamSize: 1, tickRate: 30, windowTicks: 3, map: content.map, balance: ctx.balance, mode: content.mode, pricing: content.pricing },
    onLog: (line) => log.push(line),
  });
  assert.equal(host.haltReason, null, host.haltReason?.detail);
  assert.equal(log[log.length - 1], "done", "every line arrived: " + log.slice(-3).join(" | "));
  const out: Record<string, string>[][] = defs.map(() => STATS.map(() => ({})));
  for (const line of log.slice(0, -1)) {
    const m = /^(\d+) (\d+) (\w+) ?(.*)$/.exec(line);
    assert.ok(m, `a line of the probe: ${line}`);
    out[Number(m[1]) - 1][Number(m[2]) - 1][m[3]] = m[4];
  }
  return out;
}

test("analysis: generic.analyse in Lua reads every registered and probe Program as analyse.ts does", async () => {
  const preview = previewFor("backstreet", "1v1");
  const programs = programsToCompare().map(({ label, def }) => {
    const r = preview.validate(def);
    assert.ok(r.ok && r.program, `${label}: ${r.errors.join("; ")}`);
    return { label, program: r.program as CompiledProgram };
  });
  // Every Program of every registered build and every probe Program is here.
  assert.ok(programs.some((p) => p.label === "burst/lock") && programs.some((p) => p.label === "probe onhit-all"));
  assert.ok(programs.length >= 20, `${programs.length} Programs`);
  const differences: string[] = [];
  // The one difference the port makes on purpose (common/generic.lua, end of G.analyse): of a Daemon it also
  // reads what the trigger sets off, so damage and hostile count the trigger's effects; analyse.ts does not walk
  // the trigger and reads 0 and false. The tactic never casts a passive Program, so this reaches play only through
  // "has a follow-up" when it weighs an uncertain control cast. Every other field of a Daemon must agree.
  const daemonFields = new Set<string>(["damage", "hostile"]);
  const daemons: string[] = [];
  for (let start = 0; start < programs.length; start += PER_HOST) {
    const group = programs.slice(start, start + PER_HOST);
    const lua = await luaReadings(group.map((g) => g.program.def));
    group.forEach((g, gi) => {
      STATS.forEach((stats, si) => {
        const ts: Play = analyse(g.program, stats);
        for (const field of FIELDS) {
          const a = textOf(ts[field]);
          const b = lua[gi][si][field];
          assert.ok(b !== undefined, `${g.label}: the Lua reading printed ${field}`);
          if (agree(field, a, b)) continue;
          const line = `${g.label} (stats ${si + 1}) ${field}: TypeScript ${a}, Lua ${b}`;
          if (g.program.trigger !== null && daemonFields.has(field)) daemons.push(line);
          else differences.push(line);
        }
        if (g.program.trigger !== null) {
          // Pinned, so that a change on either side shows up here: TypeScript reads nothing, Lua the trigger.
          assert.equal(ts.damage, 0, g.label);
          assert.ok(Number(lua[gi][si].damage) > 0 && lua[gi][si].hostile === "true", `${g.label}: Lua reads the trigger`);
        }
      });
    });
  }
  for (const d of daemons) console.log("  intended (Daemon trigger): " + d);
  for (const d of differences) console.log("  difference: " + d);
  assert.ok(daemons.length > 0, "the registered Daemons were compared");
  assert.deepEqual(differences, [], `${differences.length} fields differ:\n${differences.join("\n")}`);
});

// ---- 2. the package plays a build -----------------------------------------------------------------------------

test("generic: gen:burst plays its build against bot-baseline to the end, deterministic and replayable", async () => {
  const content = loadContent("backstreet", "1v1");
  const options = { seed: 1, roster: teamOf(content, "gen:burst"), rosterB: teamOf(content, "lua:bot-baseline") };
  assert.deepEqual(options.roster[0].build, BUILDS.burst, "the seat carries the registered build");
  const first = await runScriptMatch(content, options);
  assert.equal(first.summary.finished, true, `the match ended after ${first.summary.duration}`);
  assert.deepEqual(haltLines(first.scripts), []);
  assert.equal(first.scripts.length, 2);
  const generic = first.summary.players[0];
  assert.equal(generic.bot, "gen:burst");
  for (const id of ["spike", "lock"].concat(INNATE ? [] : ["uplink"])) assert.ok(generic.programs.includes(id), `owns ${id}: ${generic.programs.join(",")}`);
  assert.ok(generic.casts > 5, `${generic.casts} casts`);
  assert.deepEqual(replayMatch(content, first.log).problems, []);
  assert.equal(replayMatch(content, first.log).ok, true);
  const second = await runScriptMatch(content, options);
  assert.equal(serialiseLog(second.log), serialiseLog(first.log));
});

test("generic: without a build the package buys Augments only and casts nothing", async () => {
  const content = loadContent("backstreet", "1v1");
  const roster = teamOf(content, "lua:bot-generic");
  assert.equal(roster[0].build, undefined);
  const { summary, scripts } = await runScriptMatch(content, { seed: 2, roster, rosterB: teamOf(content, "augments"), maxMinutes: 3 });
  assert.deepEqual(haltLines(scripts), []);
  assert.equal(scripts.length, 1);
  const p = summary.players[0];
  assert.deepEqual(p.programs, []);
  if (INNATE) assert.ok(p.casts <= 4, `nothing but the Uplink it holds: ${p.casts} casts`);
  else assert.equal(p.casts, 0);
  const augments = Object.values(p.build).reduce((n, v) => n + v, 0);
  assert.ok(augments > 0, `bought Augments: ${JSON.stringify(p.build)}`);
});

// ---- 3. builds from a book ------------------------------------------------------------------------------------

function waveBook(): BuildBook {
  const raw = JSON.parse(readFileSync(join(ROOT, "docs", "design", "league", "wave-specialists.json"), "utf8")) as { strong: { name: string; build: BuildSpec }[] };
  const book: BuildBook = {};
  for (const t of raw.strong) book[t.name] = t.build;
  return book;
}

test("book: gen:<name> and ts:<name> take the build from the book; an unknown build is a readable error", async () => {
  const book = waveBook();
  assert.ok(book["wave-1"], "wave-1 is in the strong list");
  for (const [map, mode] of [["backstreet", "1v1"], ["district", "4v4"]]) {
    const content = loadContent(map, mode);
    const team = teamOf(content, "gen:wave-1", book);
    assert.equal(team.length, content.mode.teamSize);
    for (const seat of team) {
      assert.equal(seat.type, "gen:wave-1");
      assert.deepEqual(seat.build, book["wave-1"]);
    }
  }
  assert.equal(buildOf("gen:wave-1:noflee", book), book["wave-1"]);
  assert.equal(buildOf("ts:wave-1", book), book["wave-1"]);
  assert.equal(buildOf("gen:burst", book), BUILDS.burst, "a name not in the book falls back to the register");
  assert.equal(buildOf("lua:bot-needle", book), null);
  assert.equal(buildOf("poke", book), null);
  assert.throws(() => buildOf("gen:no-such-build", book), /unknown build "no-such-build" in "gen:no-such-build" \(known: .*wave-1.*poke/);
  assert.throws(() => teamOf(loadContent("backstreet", "1v1"), "ts:no-such-build", book), /unknown build "no-such-build"/);
  // ts:<name> is the TypeScript build bot: no script runs.
  const content = loadContent("backstreet", "1v1");
  const { summary, scripts } = await runScriptMatch(content, { seed: 1, roster: teamOf(content, "ts:wave-1", book), rosterB: teamOf(content, "augments"), maxMinutes: 2 });
  assert.equal(scripts.length, 0);
  assert.equal(summary.players[0].bot, "ts:wave-1");
  assert.ok(summary.players[0].programs.includes(INNATE ? "p1" : "uplink"), `the build bot bought its opening: ${summary.players[0].programs.join(",")}`);
  assert.deepEqual(summary.players[1].programs, []);
});

// ---- 4. District roles ----------------------------------------------------------------------------------------

test("district: a gen:zone team plays both lanes and the jungle without a halt", async () => {
  const content = loadContent("district", "4v4");
  const team = teamOf(content, "gen:zone");
  assert.deepEqual(team.map((s) => s.role), ["lane", "lane", "lane", "jungle"]);
  const { summary, scripts } = await runScriptMatch(content, { seed: 3, roster: team, rosterB: team, maxMinutes: 4 });
  assert.deepEqual(haltLines(scripts), []);
  assert.equal(scripts.filter((s) => s.seat < 4).length, 4);
  assert.equal(scripts.filter((s) => s.seat >= 4).length, 4);
  const players = summary.players;
  const camps = players.map((p) => p.campKills).join(",");
  assert.ok(players[3].campKills > 0 && players[7].campKills > 0, `the junglers kill camps: ${camps}`);
  for (const i of [0, 1, 2, 4, 5, 6]) assert.equal(players[i].campKills, 0, `seat ${i} stays in its lane: ${camps}`);
});

// ---- 5. probes ------------------------------------------------------------------------------------------------

test("probes: every probe is a legal build with a positive price, and every twin is in the book", () => {
  const preview = previewFor("backstreet", "1v1");
  const book = probeBook();
  const probes = Object.keys(book).filter((n) => n.includes("+"));
  assert.ok(probes.length >= Object.keys(PROBE_PROGRAMS).length, `${probes.length} probes`);
  assert.equal(twinOf("aug+heal"), "aug");
  assert.equal(twinOf("aug"), "aug");
  for (const name of Object.keys(book)) {
    const augments: Record<string, number> = {};
    const programs: ProgramDef[] = [];
    for (const step of book[name].opening) {
      if ("program" in step) {
        const r = preview.validate(step.program);
        assert.ok(r.ok, `${name}: ${r.errors.join("; ")}`);
        programs.push(step.program);
      } else if ("augment" in step) {
        augments[step.augment] = (augments[step.augment] ?? 0) + 1;
      }
    }
    if (!name.includes("+")) continue;
    assert.ok(book[twinOf(name)], `the twin of ${name} is in the book`);
    // After its own purchases a probe buys what its twin buys, in the same order. A bot continues its order at
    // the place its number of Augment levels points to, so a probe that opens with k levels has the order
    // turned by k: the level it buys after them is the twin's first.
    const levels = book[name].opening.filter((s) => "augment" in s).length;
    const twinLevels = book[twinOf(name)].opening.filter((s) => "augment" in s).length;
    const plan = book[name].plans[0];
    const twinPlan = book[twinOf(name)].plans[0];
    assert.equal(plan.length, twinPlan.length);
    for (let j = 0; j < twinPlan.length; j++) assert.equal(plan[(levels + j) % plan.length], twinPlan[(twinLevels + j) % plan.length], `${name}: purchase ${j + 1} after the opening`);
    const price = preview.price({ augments, programs });
    // Where every Operative holds the Uplink, the probe that buys one buys nothing.
    assert.ok(price > 0 || (INNATE && name.endsWith("+uplink")), `${name}: price ${price}`);
  }
});

// ---- 6. casting on the way home -------------------------------------------------------------------------------

test("retreat: bot-lockdown and bot-lockdown:noflee are different players, and both finish without a halt", async () => {
  const content = loadContent("backstreet", "1v1");
  const opponent = teamOf(content, "lua:bot-baseline");
  // A seed in which lockdown never has to flee plays the same match both ways; the habit shows in one of three.
  let differs = false;
  const seen: string[] = [];
  for (let seed = 1; seed <= 3 && !differs; seed++) {
    const flee = await runScriptMatch(content, { seed, roster: teamOf(content, "lua:bot-lockdown"), rosterB: opponent });
    const noflee = await runScriptMatch(content, { seed, roster: teamOf(content, "lua:bot-lockdown:noflee"), rosterB: opponent });
    for (const r of [flee, noflee]) {
      assert.equal(r.summary.finished, true, `the match ended after ${r.summary.duration}`);
      assert.deepEqual(haltLines(r.scripts), []);
    }
    assert.equal(noflee.summary.players[0].bot, "lua:bot-lockdown:noflee");
    differs = flee.summary.finalHash !== noflee.summary.finalHash || flee.summary.players[0].casts !== noflee.summary.players[0].casts;
    seen.push(`seed ${seed}: ${flee.summary.finalHash}, ${flee.summary.players[0].casts} casts`);
  }
  assert.ok(differs, `the same match with and without noflee: ${seen.join("; ")}`);
});

// ---- 7. Walls whose blocking was bought ------------------------------------------------------------------------

test("walls: the generic script plays a screen and a wall that stop only the enemy to the end, replayable", async () => {
  const book = JSON.parse(readFileSync(join(ROOT, "packages", "league", "test", "fixtures", "walls-builds.json"), "utf8")) as BuildBook;
  const content = loadContent("backstreet", "1v1");
  for (const name of ["wall-none-enemy", "wall-enemy-enemy"]) {
    const result = await runScriptMatch(content, { seed: 2, roster: teamOf(content, "gen:" + name, book), rosterB: teamOf(content, "lua:bot-carry") });
    assert.equal(result.summary.finished, true, `${name}: the match ended after ${result.summary.duration}`);
    assert.deepEqual(haltLines(result.scripts), []);
    const seat = result.summary.players[0];
    assert.ok(seat.programs.includes("wall"), `${name} owns its wall: ${seat.programs.join(",")}`);
    assert.ok(seat.casts > 3, `${name}: ${seat.casts} casts`);
    assert.deepEqual(replayMatch(content, result.log).problems, []);
  }
});
