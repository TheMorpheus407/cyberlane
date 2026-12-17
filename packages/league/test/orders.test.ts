// Purchase orders in play: an order handed to a script or to the TypeScript bot is the order it buys in,
// upgrades included; an order from the order file and the same order handed over play the same match; and
// every seat goes home by the Uplink it holds without buying it.
import assert from "node:assert/strict";
import { existsSync } from "node:fs";
import { test } from "node:test";
import { loadContent } from "../src/content.ts";
import type { Order } from "../src/meta/playstyles.ts";
import { HAND_ORDERS, ORDER_FILE, loadKits, readOrderFile, specOf } from "../src/meta/playstyles.ts";
import { runScriptMatch, teamOf } from "../src/scripts.ts";
import { playPairing } from "../src/scriptLeague.ts";

const EARLY_UPGRADE: Order = {
  opening: [{ program: "needle" }, { augment: "compute" }, { replace: "needle", program: "bodkin", at: 2500 }, { program: "lance" }, { augment: "integrity" }],
  cycle: ["compute", "integrity", "weapon"],
};

test("orders in play: the script and the TypeScript bot buy an upgrade at its moment and never buy the old Program back", async () => {
  const kits = await loadKits();
  // Without the sale lock: a Program used in the last 45 seconds cannot be swapped, and since balance round 3
  // neither a respawn nor a trip home outlasts that for a Program its owner keeps casting. The planner's part
  // (the moment, the swap, not buying back) is what this test is about; with the lock the step waits.
  const before = process.env.CYBERLANE_BALANCE;
  process.env.CYBERLANE_BALANCE = JSON.stringify({ credits: { usedProgramLockSeconds: 0 } });
  const content = loadContent("backstreet", "1v1");
  if (before === undefined) delete process.env.CYBERLANE_BALANCE;
  else process.env.CYBERLANE_BALANCE = before;
  const book = { early: specOf("early", EARLY_UPGRADE, kits.needle), late: specOf("late", HAND_ORDERS.needle, kits.needle) };
  for (const type of ["ord:needle:early", "ts:early"]) {
    const { summary, scripts } = await runScriptMatch(content, { seed: 2, roster: teamOf(content, type, book), rosterB: teamOf(content, "lua:bot-baseline"), maxMinutes: 9 });
    const mine = summary.players[0];
    assert.ok(mine.programs.includes("bodkin") && !mine.programs.includes("needle"), `${type} after nine minutes: ${mine.programs.join(", ")}`);
    assert.ok(mine.programs.includes("lance"), `${type}: the order goes on after the upgrade`);
    assert.ok(!mine.programs.includes("uplink"), `${type}: the Uplink is held, not bought: it is not in the build`);
    assert.deepEqual(scripts.flatMap((s) => s.log.concat(s.logTail)).filter((l) => l.includes("purchase refused")), []);
  }
  // The same script with the upgrade at 7000 Credits has not made it after four minutes.
  const { summary } = await runScriptMatch(content, { seed: 2, roster: teamOf(content, "ord:needle:late", book), rosterB: teamOf(content, "lua:bot-baseline"), maxMinutes: 4 });
  assert.ok(summary.players[0].programs.includes("needle") && !summary.players[0].programs.includes("bodkin"), summary.players[0].programs.join(", "));
});

test("orders in play: a script without Programs goes home by the Uplink it holds, and pays nothing for it", async () => {
  const content = loadContent("backstreet", "1v1");
  assert.equal(content.balance.innateUplink?.enabled, true);
  const { summary } = await runScriptMatch(content, { seed: 3, roster: teamOf(content, "lua:bot-baseline"), rosterB: teamOf(content, "augments"), maxMinutes: 10 });
  for (const p of summary.players) {
    assert.deepEqual(p.programs, [], `seat ${p.seat} (${p.bot}): nothing but Augments in the build`);
    assert.ok(p.casts > 0, `seat ${p.seat} (${p.bot}) channelled its Uplink at least once: ${p.casts} casts`);
    assert.equal(p.creditsSpent, p.buildPrice, "everything spent is in the price of the Augments");
  }
});

test("orders in play: the order file and the same order handed over are the same player", async () => {
  // Without an order file every script plays the order written in its main.lua, and there is nothing to compare.
  if (!existsSync(ORDER_FILE)) return;
  const kits = await loadKits();
  const content = loadContent("backstreet", "1v1");
  const file = readOrderFile();
  const orders = file.orders[String(content.mode.teamSize)];
  assert.ok(orders && orders.needle && orders.mire, "orders.json has the orders of the 1v1");
  const book = { n: specOf("n", orders.needle, kits.needle), m: specOf("m", orders.mire, kits.mire) };
  const fromFile = await playPairing(content, { a: "lua:bot-needle", b: "lua:bot-mire", seed: 4 }, false, 30);
  const handed = await playPairing(content, { a: "ord:needle:n", b: "ord:mire:m", seed: 4 }, false, 30, book);
  for (const key of ["winner", "minutes", "kills", "lastHits", "casts", "windows"] as const) assert.deepEqual(handed[key], fromFile[key], key);
});
