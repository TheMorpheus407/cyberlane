// The feel numbers (src/feel.ts) agree with what the match itself reports, and the report's spreads are right.
import assert from "node:assert/strict";
import { test } from "node:test";
import type { World } from "@cyberlane/sim";
import { loadContent } from "../src/content.ts";
import type { FeelCollector, MatchFeel } from "../src/feel.ts";
import { SLICE_SECONDS, createFeel } from "../src/feel.ts";
import { aggregate, formatFeel, spread } from "../src/feelReport.ts";
import { runMatch } from "../src/match.ts";

function played(minutes: number): { feel: MatchFeel; summary: ReturnType<typeof runMatch>["summary"] } {
  const content = loadContent("backstreet", "1v1");
  let collector: FeelCollector | null = null;
  let world: World | null = null;
  const { summary } = runMatch(content, {
    seed: 3,
    maxMinutes: minutes,
    keepLog: false,
    observe: (ctx, w) => {
      world = w;
      collector = createFeel(ctx, w);
      return collector;
    },
  });
  assert.ok(collector !== null && world !== null);
  return { feel: (collector as FeelCollector).result(world as World), summary };
}

test("feel: Credits, time and deaths of a short match add up to what the match reports", () => {
  const { feel, summary } = played(5);
  assert.equal(feel.seconds, summary.durationSeconds);
  assert.equal(feel.seats.length, summary.players.length);
  const content = loadContent("backstreet", "1v1");
  const overrides = content.mode.balanceOverrides as { credits?: { passivePerSecond?: number } } | undefined;
  const passivePerSecond = overrides?.credits?.passivePerSecond ?? content.balance.credits.passivePerSecond;
  for (const seat of feel.seats) {
    const player = summary.players[seat.seat];
    assert.equal(seat.slices.reduce((n, s) => n + s.earned, 0), player.creditsEarned, "the slices hold everything the seat earned");
    assert.equal(seat.slices.length, Math.ceil(feel.seconds / SLICE_SECONDS));
    assert.ok(Math.abs(seat.slices[0].passive - passivePerSecond * SLICE_SECONDS) <= passivePerSecond, `passive income of a full slice: ${seat.slices[0].passive}`);
    for (const s of seat.slices) assert.ok(s.lastHits + s.takedowns <= s.earned, "sources never exceed the slice");
    assert.ok(Math.abs(seat.aliveSeconds + seat.deadSeconds - feel.seconds) < 0.2, "alive and dead time are the whole match");
    assert.equal(seat.deaths.length, player.deaths);
    for (const d of seat.deaths) assert.ok(d.respawnSeconds > 0 && d.second <= feel.seconds);
    assert.ok(seat.idleSeconds <= seat.aliveSeconds + 0.1 && seat.baseSeconds <= seat.aliveSeconds + 0.1);
    assert.ok(seat.unspentShare >= 0 && seat.unspentShare <= 1);
    assert.equal(seat.priceAt.length, 2, "prices were noted at minutes 2 and 4");
    assert.ok(seat.lastHits <= player.lastHits);
    for (const t of seat.trips) assert.ok(t.second <= feel.seconds && (t.awaySeconds === null || t.awaySeconds >= 0));
  }
  assert.equal(feel.kills, summary.players.reduce((n, p) => n + p.deaths, 0));
  assert.equal(feel.structures.length, summary.structures.filter((s) => s.change === "destroyed").length);
  assert.equal(feel.referenceTtk.length, 1, "one reference at minute 3");
  assert.ok(feel.referenceTtk[0].seconds > 3 && feel.referenceTtk[0].seconds < 30, `${feel.referenceTtk[0].seconds} s`);
});

test("feel: the same match gives the same numbers", () => {
  assert.deepEqual(played(2).feel, played(2).feel);
});

test("feel report: spreads and shares of a made-up sample", () => {
  const s = spread([1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11]);
  assert.deepEqual([s.n, s.p10, s.median, s.p90, s.mean], [11, 2, 6, 10, 6]);
  assert.equal(spread([]).n, 0);
  const { feel } = played(2);
  const record = { map: "backstreet", mode: "1v1", seed: 3, bots: ["laner", "laner"], winner: null, finished: false, feel };
  const report = aggregate([record, record]);
  assert.equal(report.matches, 2);
  assert.equal(report.unfinished, 2);
  assert.equal(report.spreads["match length, minutes"].n, 2);
  assert.equal(report.spreads["match length, minutes"].median, feel.seconds / 60);
  assert.equal(report.shares["matches without a kill"].of, 2);
  assert.ok(Object.keys(report.byBot).includes("laner"));
  assert.match(formatFeel(report, "title"), /^title\n2 matches, 2 not finished/);
});
