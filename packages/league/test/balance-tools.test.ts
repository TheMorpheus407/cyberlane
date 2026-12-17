// The tools of a balance round: win rates with their intervals, the confirmation and probe lists and reports,
// the match-length line, the journal key, rule and coefficient patches through the environment, the team
// numbers of the telemetry, and the command line of the script league.
import assert from "node:assert/strict";
import { spawn } from "node:child_process";
import { mkdirSync, readFileSync } from "node:fs";
import { dirname, join } from "node:path";
import { test } from "node:test";
import { fileURLToPath } from "node:url";
import { BUILDS } from "@cyberlane/botclient";
import { loadContent } from "../src/content.ts";
import { runMatch } from "../src/match.ts";
import { twinOf } from "../src/probes.ts";
import type { MatchRecord, Pairing } from "../src/scriptLeague.ts";
import { codeFingerprint, confirmList, formatConfirm, formatProbes, formatTable, lengthLine, pairingKey, probeList, scriptType, standing } from "../src/scriptLeague.ts";
import { wilson } from "../src/search/stats.ts";

const CLI = join(dirname(fileURLToPath(import.meta.url)), "..", "src", "cli", "scripts.ts");
// Journals of the command-line test go into the league's output folder (ignored by the repository: out/).
const SCRATCH = join(process.env.CYBERLANE_TEST_SCRATCH ?? join(dirname(fileURLToPath(import.meta.url)), "..", "out"), "test-journals");

/** A record of a match that never ran: only the fields the reports read carry meaning. */
function rec(a: string, b: string, winner: string | null, more: Partial<MatchRecord> = {}): MatchRecord {
  return {
    a,
    b,
    seed: 1,
    map: "backstreet",
    mode: "1v1",
    finished: winner !== null,
    winner,
    minutes: 12,
    halts: [],
    replayIdentical: null,
    wallSeconds: 1,
    packSeconds: 0,
    luaSeconds: 0,
    scripts: 2,
    windows: 100,
    instructionsPeak: 0,
    instructionsMean: 0,
    memoryPeakBytes: 0,
    kills: [0, 0],
    lastHits: [0, 0],
    denies: [0, 0],
    casts: [0, 0],
    ...more,
  };
}

/** `n` matches of `type` against `other`, sides alternating, of which `type` wins `wins` and loses the rest. */
function series(type: string, other: string, n: number, wins: number, more: Partial<MatchRecord> = {}): MatchRecord[] {
  const out: MatchRecord[] = [];
  for (let i = 0; i < n; i++) {
    const first = i % 2 === 0;
    const won = i < wins;
    out.push(rec(first ? type : other, first ? other : type, won === first ? "A" : "B", { seed: Math.floor(i / 2) + 1, ...more }));
  }
  return out;
}

/** The row of a report that starts with `name`. */
function row(report: string, name: string): string {
  const line = report.split("\n").find((l) => l.startsWith(name + " "));
  assert.ok(line, `a row for ${name} in:\n${report}`);
  return line;
}

// ---- 1. standing ------------------------------------------------------------------------------------------------

test("standing: wins count one, draws and unfinished matches a half, with the Wilson interval", () => {
  const x = "gen:x";
  const records = [
    rec(x, "lua:bot-needle", "A", { minutes: 10 }),
    rec("lua:bot-needle", x, "B", { minutes: 12 }),
    rec(x, "lua:bot-ghost", "B", { minutes: 14 }),
    rec("lua:bot-ghost", x, "draw", { minutes: 16 }),
    rec(x, "lua:bot-ghost", null, { minutes: 18 }),
    rec("lua:bot-needle", "lua:bot-ghost", "A", { minutes: 99 }),
  ];
  const s = standing(records, x);
  assert.equal(s.games, 5);
  assert.equal(s.wins, 3);
  assert.equal(s.rate, 0.6);
  assert.equal(s.minutes, 14);
  const ci = wilson(3, 5);
  assert.equal(s.low, ci.low);
  assert.equal(s.high, ci.high);
  assert.ok(s.low < 0.6 && s.high > 0.6 && s.low > 0 && s.high < 1);
  // The reference values of the Wilson interval for 3 of 5 at 95 %.
  assert.ok(Math.abs(ci.low - 0.2307) < 1e-3 && Math.abs(ci.high - 0.8824) < 1e-3, `${ci.low} ${ci.high}`);
  const none = standing(records, "gen:absent");
  assert.deepEqual(none, { games: 0, wins: 0, rate: 0, low: 0, high: 1, minutes: 0 });
  const all = standing(series(x, "lua:bot-needle", 20, 20), x);
  assert.equal(all.rate, 1);
  assert.equal(all.high, 1);
  assert.ok(all.low > 0.8);
});

// ---- 2. confirmation and probes --------------------------------------------------------------------------------

test("lists: confirm meets every reference on both sides in every seed; probes meet their twins", () => {
  const candidates = ["gen:a", "gen:b", "ts:c"];
  const refs = ["needle", "ghost"];
  const seeds = [1, 2, 3];
  const list = confirmList(candidates, seeds, refs);
  assert.equal(list.length, candidates.length * refs.length * seeds.length * 2);
  const has = (p: Pairing): boolean => list.some((q) => q.a === p.a && q.b === p.b && q.seed === p.seed);
  for (const c of candidates) {
    for (const ref of refs) {
      for (const seed of seeds) {
        assert.ok(has({ a: c, b: scriptType(ref), seed }), `${c} against ${ref}, seed ${seed}`);
        assert.ok(has({ a: scriptType(ref), b: c, seed }), `${ref} against ${c}, seed ${seed}`);
      }
    }
  }
  assert.equal(new Set(list.map((p) => JSON.stringify(p))).size, list.length, "no pairing twice");
  // The default reference group is the eleven example bots.
  assert.equal(confirmList(["gen:a"], [1]).length, 22);
  const probes = ["aug+heal", "aug+dash"];
  const plist = probeList(probes, [1, 2], twinOf);
  assert.equal(plist.length, probes.length * 2 * 2);
  for (const p of probes) {
    for (const seed of [1, 2]) {
      assert.ok(plist.some((q) => q.a === "gen:" + p && q.b === "gen:aug" && q.seed === seed));
      assert.ok(plist.some((q) => q.a === "gen:aug" && q.b === "gen:" + p && q.seed === seed));
    }
  }
});

test("reports: formatConfirm gives above, below and open, and counts the candidates above 65 %", () => {
  const strong = "gen:strong";
  const weak = "gen:weak";
  const edge = "gen:edge";
  const records = [
    ...series(strong, scriptType("needle"), 20, 20),
    ...series(strong, scriptType("ghost"), 20, 20),
    ...series(weak, scriptType("needle"), 20, 0),
    ...series(weak, scriptType("ghost"), 20, 0),
    ...series(edge, scriptType("needle"), 6, 4),
    ...series(edge, scriptType("ghost"), 4, 3),
  ];
  assert.ok(standing(records, edge).rate === 0.7 && standing(records, edge).low < 0.65, "edge is above 65 % with an open interval");
  const report = formatConfirm(records, [strong, weak, edge], ["needle", "ghost", "ram"]);
  assert.match(report, /^backstreet 1v1: 3 candidates against 2 reference scripts, sides swapped, 90 matches/);
  assert.match(report, /95 % interval/);
  assert.match(row(report, strong), / above /);
  assert.match(row(report, strong), /40\/40 +100 %/);
  assert.match(row(report, weak), / below /);
  assert.match(row(report, edge), / open /);
  assert.match(row(report, edge), /7\/10 +70 %/);
  // Against each reference: the edge candidate won 4 of 6 against needle and 3 of 4 against ghost.
  assert.match(row(report, edge), / 67 +75$/);
  assert.match(report, /mean win rate 57 %; 2 of 3 candidates above 65 %, 1 of them with the whole 95 % interval above 65 %/);
  assert.match(report, /match length: mean 12\.0 minutes/);
  assert.match(report, /every match ended, no script was halted/);
  // A candidate without records is not counted; a halted script is a problem (edge won it: 8 of 11, still above).
  const halted = [...records, rec(edge, scriptType("ghost"), "A", { halts: ["seat 0 (x) halted at tick 9: boom"] })];
  const second = formatConfirm(halted, [strong, weak, edge, "gen:absent"], ["needle", "ghost"]);
  assert.match(second, /2 of 3 candidates above 65 %/);
  assert.match(second, /1 PROBLEMS:\n {2}backstreet 1v1 seed 1 gen:edge against ghost: seat 0 \(x\) halted at tick 9: boom/);
  assert.equal(formatConfirm([], [strong]), "no matches");
});

test("reports: formatProbes gives too cheap, too dear and open, with the price of each probe", () => {
  const records = [
    ...series("gen:aug+cheap", "gen:aug", 30, 30),
    ...series("gen:aug+dear", "gen:aug", 30, 0),
    ...series("gen:aug+even", "gen:aug", 10, 5),
  ];
  const prices: Record<string, number> = { "aug+cheap": 410, "aug+dear": 1250, "aug+even": 777, "aug+unplayed": 5 };
  const report = formatProbes(records, ["aug+cheap", "aug+dear", "aug+even", "aug+unplayed"], (n) => prices[n]);
  assert.match(report, /^backstreet 1v1: 4 probes, each against its twin .*, 70 matches/);
  assert.match(row(report, "aug+cheap"), /^aug\+cheap +410 +30\/30 +100 % +\d+ to 100 % +too cheap /);
  assert.match(row(report, "aug+dear"), /^aug\+dear +1250 +0\/30 +0 % +0 to \d+ % +too dear /);
  assert.match(row(report, "aug+even"), /^aug\+even +777 +5\/10 +50 % +\d+ to \d+ % +open /);
  assert.ok(!report.includes("aug+unplayed "), "a probe without matches has no row");
  assert.match(report, /every match ended, no script was halted/);
  assert.equal(formatProbes([], ["aug+cheap"], () => 0), "no matches");
});

// ---- 3. table and match length ---------------------------------------------------------------------------------

test("reports: formatTable shows the 95 % interval and the match length; lengthLine uses the map's target", () => {
  const needle = scriptType("needle");
  const ghost = scriptType("ghost");
  // Needle wins the first three (as A, as B, as A) and loses the last one (ghost wins as A).
  const records = [
    rec(needle, ghost, "A", { minutes: 9, seed: 1 }),
    rec(ghost, needle, "B", { minutes: 12, seed: 1 }),
    rec(needle, ghost, "A", { minutes: 14, seed: 2 }),
    rec(ghost, needle, "A", { minutes: 17, seed: 2 }),
  ];
  const table = formatTable(records);
  const header = table.split("\n")[1];
  assert.match(header, /rate +95 % interval/);
  const ci = wilson(3, 4);
  assert.match(row(table, "needle"), new RegExp(` ${(ci.low * 100).toFixed(0)} to ${(ci.high * 100).toFixed(0)} %`));
  assert.match(table, /match length: mean 13\.0 minutes, median 14\.0, 50 % inside the target of 10 to 15 minutes, 25 % shorter, 25 % longer/);
  assert.equal(lengthLine(records), "match length: mean 13.0 minutes, median 14.0, 50 % inside the target of 10 to 15 minutes, 25 % shorter, 25 % longer");
  const district = [19, 25, 31, 25].map((m) => rec(needle, ghost, "A", { map: "district", mode: "4v4", minutes: m }));
  assert.equal(lengthLine(district), "match length: mean 25.0 minutes, median 25.0, 50 % inside the target of 20 to 30 minutes, 25 % shorter, 25 % longer");
  assert.match(formatTable(district), /target of 20 to 30 minutes/);
  assert.equal(lengthLine([]), "");
});

// ---- 4. journal key ---------------------------------------------------------------------------------------------

test("journal: pairingKey changes with everything a match depends on; codeFingerprint is stable", () => {
  const content = loadContent("backstreet", "1v1");
  const bookA = { x: BUILDS.burst };
  const bookB = { x: BUILDS.poke };
  const p: Pairing = { a: "gen:x", b: scriptType("needle"), seed: 1 };
  const key = pairingKey(content, p, true, 60, bookA);
  assert.match(key, /^[0-9a-f]+$/);
  assert.equal(pairingKey(content, { ...p }, true, 60, { x: JSON.parse(JSON.stringify(BUILDS.burst)) as typeof BUILDS.burst }), key, "equal input, equal key");
  const others: Record<string, string> = {
    "another seed": pairingKey(content, { ...p, seed: 2 }, true, 60, bookA),
    "the sides swapped": pairingKey(content, { a: p.b, b: p.a, seed: 1 }, true, 60, bookA),
    "another build behind gen:x": pairingKey(content, p, true, 60, bookB),
    "without verify": pairingKey(content, p, false, 60, bookA),
    "another safety limit": pairingKey(content, p, true, 30, bookA),
    "another mode": pairingKey(loadContent("backstreet", "2v2"), p, true, 60, bookA),
  };
  for (const [what, other] of Object.entries(others)) assert.notEqual(other, key, what);
  assert.equal(new Set(Object.values(others)).size, Object.keys(others).length, "all keys differ from each other too");
  // A registered build: the key does not need a book.
  assert.equal(pairingKey(content, { a: "gen:burst", b: "augments", seed: 1 }, true, 60), pairingKey(content, { a: "gen:burst", b: "augments", seed: 1 }, true, 60, {}));
  const print = codeFingerprint();
  assert.equal(typeof print, "string");
  assert.ok(print.length > 0);
  assert.equal(codeFingerprint(), print);
});

// ---- 5. rule and coefficient patches through the environment ---------------------------------------------------

test("content: CYBERLANE_BALANCE and CYBERLANE_PRICING patch the content and its fingerprints", () => {
  const saved = { balance: process.env.CYBERLANE_BALANCE, pricing: process.env.CYBERLANE_PRICING };
  try {
    delete process.env.CYBERLANE_BALANCE;
    delete process.env.CYBERLANE_PRICING;
    const plain = loadContent("backstreet", "1v1");
    assert.equal(plain.balance.waveRules?.areaDroneHits, 1, "the shipped value: the provisional recommendation of balance round 1");
    const droneValue = plain.pricing.coefficients.droneValue.value;

    process.env.CYBERLANE_BALANCE = '{"waveRules":{"areaDroneHits":2}}';
    const patched = loadContent("backstreet", "1v1");
    assert.equal(patched.balance.waveRules?.areaDroneHits, 2);
    assert.ok(patched.balance.waveRules?.guardRange !== undefined);
    assert.equal(patched.balance.waveRules?.guardRange, plain.balance.waveRules?.guardRange, "the rest of the section stays");
    assert.notEqual(patched.fingerprint.balance, plain.fingerprint.balance);
    assert.equal(patched.fingerprint.map, plain.fingerprint.map);
    assert.equal(patched.fingerprint.pricing, plain.fingerprint.pricing);
    process.env.CYBERLANE_BALANCE = '{"waveRules":{"noSuchRule":1}}';
    assert.throws(() => loadContent("backstreet", "1v1"), /unknown value balance\.waveRules\.noSuchRule/);
    delete process.env.CYBERLANE_BALANCE;

    process.env.CYBERLANE_PRICING = '{"droneValue":0.6}';
    const priced = loadContent("backstreet", "1v1");
    assert.notEqual(droneValue, 0.6);
    assert.equal(priced.pricing.coefficients.droneValue.value, 0.6);
    assert.notEqual(priced.fingerprint.pricing, plain.fingerprint.pricing);
    assert.equal(priced.fingerprint.balance, plain.fingerprint.balance);
    process.env.CYBERLANE_PRICING = '{"droneValue":"0.6"}';
    assert.throws(() => loadContent("backstreet", "1v1"), /CYBERLANE_PRICING: "droneValue" must be a number/);
    delete process.env.CYBERLANE_PRICING;

    const again = loadContent("backstreet", "1v1");
    assert.deepEqual(again.fingerprint, plain.fingerprint, "without the variables everything is as before");
  } finally {
    if (saved.balance === undefined) delete process.env.CYBERLANE_BALANCE;
    else process.env.CYBERLANE_BALANCE = saved.balance;
    if (saved.pricing === undefined) delete process.env.CYBERLANE_PRICING;
    else process.env.CYBERLANE_PRICING = saved.pricing;
  }
});

// ---- 6. team telemetry ------------------------------------------------------------------------------------------

test("telemetry: a match with telemetry counts what each team did to Drones and structures", () => {
  const content = loadContent("backstreet", "1v1");
  const { summary } = runMatch(content, { seed: 1, maxMinutes: 6, telemetry: true });
  const teams = summary.teamTelemetry;
  assert.ok(teams, "teamTelemetry is there");
  assert.equal(teams.length, 2);
  assert.deepEqual(teams.map((t) => t.team), [0, 1]);
  for (const t of teams) {
    const numbers = [...Object.values(t.structureDamage), ...Object.values(t.droneDamage), t.droneSeconds, t.droneSecondsAtStructure, t.operativeSecondsAtStructure, t.operativeSecondsCovered];
    for (const n of numbers) assert.ok(Number.isFinite(n) && n >= 0, `team ${t.team}: ${JSON.stringify(t)}`);
    assert.ok(t.droneSeconds > 0, `team ${t.team} had Drones`);
    assert.ok(t.droneDamage.drone > 0, `team ${t.team}: its Drones hit enemy Drones`);
    assert.ok(t.operativeSecondsCovered <= t.operativeSecondsAtStructure + 1e-9);
  }
  assert.equal(runMatch(content, { seed: 1, maxMinutes: 1 }).summary.teamTelemetry, undefined, "without telemetry there are no team numbers");
});

// ---- 7. the command line ----------------------------------------------------------------------------------------

/**
 * Runs the command line. `limitMs` is a safety net, not a measurement: a command that has not exited by then is
 * stopped, and the test fails with `stuck` as the reason.
 */
function run(args: string[], limitMs?: number, stuck = ""): Promise<{ code: number | null; out: string; err: string }> {
  return new Promise((resolve, reject) => {
    const child = spawn(process.argv[0], [CLI, ...args], { stdio: ["ignore", "pipe", "pipe"] });
    let out = "";
    let err = "";
    const timer =
      limitMs === undefined
        ? null
        : setTimeout(() => {
            child.kill("SIGKILL");
            reject(new Error(`"${args.join(" ")}" did not exit within ${limitMs / 1000} s (output so far: ${JSON.stringify(out.slice(-200))}): ${stuck}`));
          }, limitMs);
    child.stdout.on("data", (chunk) => {
      out += chunk.toString();
    });
    child.stderr.on("data", (chunk) => {
      err += chunk.toString();
    });
    child.on("error", reject);
    child.on("close", (code) => {
      if (timer) clearTimeout(timer);
      resolve({ code, out, err });
    });
  });
}

test("cli: --help, help, -h and no task print the usage; an unknown task is an error", async () => {
  for (const args of [["--help"], ["help"], ["-h"], []]) {
    // The usage and nothing else: no match is started (the command used to start the completion run instead).
    // How fast it answers is measured by `npm run perf`.
    const r = await run(args, 180_000, "the usage should print without starting any match");
    assert.equal(r.code, 0, `${args.join(" ")}: ${r.err}`);
    assert.ok(r.out.startsWith("node packages/league/src/cli/scripts.ts <task>"), `${args.join(" ")}: ${r.out.slice(0, 80)}`);
    assert.match(r.out, /Tasks\n {2}finish/);
    assert.ok(r.out.endsWith("(see packages/league/src/content.ts).\n"), `${args.join(" ")}: the output ends with the usage: ${JSON.stringify(r.out.slice(-120))}`);
    assert.equal(r.out.split("node packages/league/src/cli/scripts.ts <task>").length, 2, "the usage once");
  }
  const bad = await run(["no-such-task"]);
  assert.equal(bad.code, 1);
  assert.match(bad.err, /unknown task "no-such-task"/);
});

test("cli: a duel with --journal is answered from the journal the second time", async () => {
  mkdirSync(SCRATCH, { recursive: true });
  const journal = join(SCRATCH, `journal-${process.hrtime.bigint()}.jsonl`);
  const args = ["duel", "--a", "augments", "--b", "dodger", "--seeds", "1", "--max-minutes", "2", "--journal", journal];
  const first = await run(args);
  // Two minutes end no match: the command says so with exit code 2.
  assert.equal(first.code, 2, first.err);
  assert.match(first.out, /2 matches, \d+ game minutes; 2 played in \d+ s on 1 process, 0 taken from the journal/);
  assert.equal(readFileSync(journal, "utf8").trim().split("\n").length, 2);
  const second = await run(args);
  assert.equal(second.code, 2, second.err);
  assert.match(second.out, /0 played in \d+ s on 1 process, 2 taken from the journal/);
  const result = (out: string): string => out.split("\n\n")[0];
  assert.match(result(first.out), /^backstreet 1v1: augments against dodger, 2 matches, sides swapped/);
  assert.equal(result(second.out), result(first.out));
  assert.equal(readFileSync(journal, "utf8").trim().split("\n").length, 2, "nothing was added the second time");
});
