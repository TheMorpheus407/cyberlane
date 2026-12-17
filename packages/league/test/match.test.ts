import assert from "node:assert/strict";
import { test } from "node:test";
import { intOption, parseArgs, seedList } from "../src/args.ts";
import { loadContent } from "../src/content.ts";
import { parseLog, serialiseLog } from "../src/log.ts";
import { formatSummary, formatTime, runMatch } from "../src/match.ts";
import { replayMatch } from "../src/replay.ts";

test("args: options, flags, positionals and seed lists", () => {
  const a = parseArgs(["--map", "district", "--seed=7", "--no-log", "file.jsonl"]);
  assert.deepEqual(a.options, { map: "district", seed: "7", "no-log": "true" });
  assert.deepEqual(a.positional, ["file.jsonl"]);
  assert.equal(intOption(a, "seed", 1), 7);
  assert.equal(intOption(a, "missing", 42), 42);
  assert.throws(() => intOption(parseArgs(["--seed", "x"]), "seed", 1), /must be an integer/);
  assert.deepEqual(seedList("1-3,7,10-11"), [1, 2, 3, 7, 10, 11]);
  assert.throws(() => seedList("5-2"), /invalid seed list/);
});

test("content: loads map, balance and mode, and refuses mismatches", () => {
  const c = loadContent("backstreet", "1v1");
  assert.equal(c.map.id, "backstreet");
  assert.equal(c.mode.teamSize, 1);
  assert.match(c.fingerprint.balance, /^[0-9a-f]{16}$/);
  assert.throws(() => loadContent("backstreet", "4v4"), /not played on backstreet/);
  assert.throws(() => loadContent("district", "9v9"), /unknown mode/);
  assert.throws(() => loadContent("../secrets", "1v1"), /invalid map id/);
});

test("formatTime: match time as minutes and seconds", () => {
  assert.equal(formatTime(0, 30), "0:00");
  assert.equal(formatTime(30 * 65, 30), "1:05");
  assert.equal(formatTime(30 * 60 * 25 + 29, 30), "25:00");
});

test("match: a Backstreet 1v1 runs to a destroyed Core and reports it", () => {
  const content = loadContent("backstreet", "1v1");
  const { log, summary } = runMatch(content, { seed: 3 });
  assert.equal(summary.finished, true);
  assert.equal(summary.aborted, false);
  assert.ok(summary.winner === "A" || summary.winner === "B" || summary.winner === "draw");
  assert.ok(summary.durationSeconds > 60 && summary.durationSeconds < 90 * 60);
  assert.equal(summary.players.length, 2);
  for (const p of summary.players) {
    assert.equal(p.credits + p.creditsSpent, p.creditsEarned);
    assert.ok(p.lastHits >= 0 && p.kills >= 0);
  }
  const loser = summary.winner === "A" ? "B" : "A";
  const last = summary.structures[summary.structures.length - 1];
  assert.deepEqual([last.structure, last.change], [`${loser}.core`, "destroyed"]);
  assert.ok(summary.structures.some((e) => e.structure === `${loser}.mid.gate` && e.change === "down"), "the Gate fell before the Core");
  assert.equal(log.windows.length, summary.windows);
  assert.equal(log.end.winner, summary.winner);
  assert.equal(log.end.h, summary.finalHash);
  // How fast a match runs against the machine's clock is measured by `npm run perf` on a quiet machine; here only
  // that the summary reports it.
  assert.ok(Number.isFinite(summary.gameMinutesPerSecond) && summary.gameMinutesPerSecond > 0, `game minutes per second: ${summary.gameMinutesPerSecond}`);
  assert.match(formatSummary(summary), /backstreet 1v1 seed 3: winner [AB]/);
});

test("match: the same seed gives the same match, another seed another one", () => {
  const content = loadContent("backstreet", "1v1");
  const a = runMatch(content, { seed: 5 });
  const b = runMatch(content, { seed: 5 });
  const c = runMatch(content, { seed: 6 });
  assert.equal(serialiseLog(a.log), serialiseLog(b.log), "identical hashes and commands in every window");
  assert.notEqual(a.summary.finalHash, c.summary.finalHash);
});

test("replay: a log reproduces every window hash without bots", () => {
  const content = loadContent("backstreet", "2v2");
  const { log, summary } = runMatch(content, { seed: 2 });
  const fromDisk = parseLog(serialiseLog(log));
  assert.deepEqual(fromDisk, log, "the log survives being written and read");
  const r = replayMatch(content, fromDisk);
  assert.deepEqual(r.problems, []);
  assert.equal(r.ok, true);
  assert.equal(r.windowsChecked, log.windows.length);
  assert.equal(r.finalHash, summary.finalHash);
  assert.equal(r.winner, summary.winner);
});

test("replay: a tampered log is detected at the window where it diverges", () => {
  const content = loadContent("backstreet", "1v1");
  const { log } = runMatch(content, { seed: 4 });
  const tampered = parseLog(serialiseLog(log));
  const index = tampered.windows.findIndex((w, i) => i > 200 && w.c !== undefined && w.c.some((c) => c[2].type === "move"));
  const entry = tampered.windows[index];
  for (const c of entry.c ?? []) if (c[2].type === "move") c[2] = { type: "move", x: c[2].x + 2, y: c[2].y };
  const r = replayMatch(content, tampered);
  assert.equal(r.ok, false);
  assert.ok(r.firstMismatch > entry.w && r.firstMismatch <= entry.w + 3, `diverged at window ${r.firstMismatch}, changed ${entry.w}`);
  assert.notEqual(r.expected, r.actual);
});

test("replay: changed content is reported", () => {
  const content = loadContent("backstreet", "1v1");
  const { log } = runMatch(content, { seed: 4, maxMinutes: 2 });
  const other = loadContent("backstreet", "1v1");
  other.balance.operative.attack.damage += 1;
  other.fingerprint.balance = "0000000000000000";
  const r = replayMatch(other, log);
  assert.equal(r.ok, false);
  assert.ok(r.problems.some((p) => /balance.json differs/.test(p)));
});

test("match: the safety limit stops a match and marks it as failed", () => {
  const { log, summary } = runMatch(loadContent("backstreet", "1v1"), { seed: 1, maxMinutes: 2 });
  assert.equal(summary.finished, false);
  assert.equal(summary.aborted, true);
  assert.equal(summary.winner, null);
  assert.equal(summary.duration, "2:00");
  assert.equal(log.end.aborted, true);
  assert.match(formatSummary(summary), /ABORTED by the safety limit \(failed run\)/);
});

test("match: a District 4v4 with eight bots ends with a destroyed Core and replays identically", () => {
  const content = loadContent("district", "4v4");
  const { log, summary } = runMatch(content, { seed: 1 });
  assert.equal(summary.finished, true);
  assert.equal(summary.players.length, 8);
  assert.deepEqual(summary.players.map((p) => p.bot), ["laner", "laner", "denier", "jungler", "laner", "laner", "denier", "jungler"]);
  assert.ok(summary.players.filter((p) => p.bot === "jungler").every((p) => p.campKills > 0), "junglers cleared camps");
  assert.ok(summary.players.some((p) => p.denies > 0), "a denier denied");
  assert.ok(summary.structures.some((e) => e.structure.endsWith(".core") && e.change === "destroyed"));
  const r = replayMatch(content, log);
  assert.deepEqual(r.problems, []);
});

test("match: the roster must fit the team size", () => {
  assert.throws(() => runMatch(loadContent("backstreet", "1v1"), { seed: 1, roster: [] }), /roster needs 1 bots/);
});
