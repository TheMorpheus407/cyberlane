// The neutral objectives in league matches (M5): script teams and the default bots play them, the summary counts
// what each team got, and a match with them replays to identical hashes.
import assert from "node:assert/strict";
import { test } from "node:test";
import { loadContent } from "../src/content.ts";
import { formatSummary, runMatch } from "../src/match.ts";
import { replayMatch } from "../src/replay.ts";
import { haltLines, runScriptMatch, teamOf } from "../src/scripts.ts";

test("district: a script team plays camps, buffs and the Relay; the variant noobjectives leaves them alone; the replay is identical", async () => {
  const content = loadContent("district", "4v4");
  const { log, summary, scripts } = await runScriptMatch(content, {
    seed: 2,
    roster: teamOf(content, "lua:bot-lockdown:noobjectives"),
    rosterB: teamOf(content, "lua:bot-baseline"),
    maxMinutes: 9,
  });
  assert.deepEqual(haltLines(scripts), [], "no script was halted");
  const o = summary.objectives;
  assert.ok(o.camps[0] > 0 && o.camps[1] > 0, `both junglers clear camps (${o.camps})`);
  assert.ok(o.buffs[1] > 0, "the team that plays the objectives collects buffs");
  assert.ok(o.relayCaptures[1] > 0 && o.relaySeconds[1] > 60 && o.relayCredits[1] > 0, "and holds the Relay");
  assert.deepEqual([o.relayCaptures[0], o.wreckers[0]], [0, 0], "the team with the variant does neither");
  assert.equal(o.relayCredits[0], 0);
  assert.ok(o.leadByMinute.length >= 8, "the Credit lead is noted every minute");
  assert.ok(o.events.every((e) => e.team === 1 || e.kind === "steal"), "every take is team B's");
  assert.match(formatSummary(summary), /objectives \(A:B\): camps \d+:\d+/);
  assert.ok(replayMatch(content, log).ok, "the command log replays to the same hashes");
});

test("district: the default bots take Relay, buffs and the Wrecker in a full match, and it replays", () => {
  const content = loadContent("district", "4v4");
  const { log, summary } = runMatch(content, { seed: 3 });
  assert.ok(summary.finished);
  const o = summary.objectives;
  assert.ok(o.relayCaptures[0] + o.relayCaptures[1] >= 2, `Relay captures ${o.relayCaptures}`);
  assert.ok(o.buffs[0] > 0 && o.buffs[1] > 0, `buffs ${o.buffs}`);
  assert.ok(o.wreckers[0] + o.wreckers[1] >= 1, `Wreckers ${o.wreckers}`);
  assert.ok(o.relayCredits[0] + o.relayCredits[1] > 0);
  assert.ok(replayMatch(content, log).ok);
});
