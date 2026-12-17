// Build orders stored by the build of 2026-11-23 afternoon (format 1) in the build of 2026-11-24 (there a
// Program was bought twice although the second click was meant as an upgrade). Format 1 stored a
// Program purchase as `add:<entry>`, which buys one more copy whenever it is replayed; an order the afternoon
// editor recorded with a second click on the same starter therefore bought the Program twice. Format 2 names the
// instance; old orders are migrated and a repeat waits for the player's word.
import assert from "node:assert/strict";
import { test } from "node:test";
import type { BuildRequest, Command } from "@cyberlane/protocol";
import { checkPresetLibrary, PRESET_FORMAT } from "@cyberlane/protocol";
import { createPreview } from "@cyberlane/sim";
import type { LiveMatch } from "@cyberlane/server";
import { startServer } from "@cyberlane/server";
import { scene } from "../../sim/test/helpers.ts";
import { ManualClock } from "../../server/test/clock.ts";
import { connect } from "../../server/test/helpers.ts";
import { AutoBuy } from "../src/presets/autoBuy.ts";
import { advanceByPurchase, planAutoBuy } from "../src/presets/autoBuyPlan.ts";
import { checkOrder, confirmRepeat, migrateSteps, problemNote, resolveEntry } from "../src/presets/entries.ts";
import { migrateLibrary } from "../src/presets/library.ts";
import { appendEntry, replayOrder } from "../src/presets/orderModel.ts";
import { matchesPurchase } from "../src/shop/purchase.ts";

const { ctx } = scene({ uplink: true });
const preview = createPreview(ctx.balance, ctx.pricingData, ctx.windowTicks, ctx.teamSize);
const same = (a: BuildRequest, b: BuildRequest): boolean => matchesPurchase(a, b, preview);
const EMPTY: BuildRequest = { augments: {}, programs: [] };
const ids = (b: BuildRequest): string[] => (b.programs ?? []).map((p) => p.id);

/** Step ids exactly as the afternoon build offered them for the Needle; they still exist today. */
const CAST_TIME_UP = "prog:needle:root:castTime:up";
const BANDWIDTH_UP = "prog:needle:root.cost:bandwidth:up";
/** The case: the Needle, an upgrade, then a second click on the Needle's starter meant as an upgrade. */
const AFTERNOON = ["add:needle", CAST_TIME_UP, "add:needle", "stat:weapon:up", BANDWIDTH_UP];
/** The library as the afternoon build wrote it to localStorage and to the account (no format number). */
const STORED = { presets: [{ id: "p1", name: "Needle carry", figure: null, steps: AFTERNOON }], chosen: { sudo: "p1" } };

test("format 1: replaying the afternoon order buys the Needle twice", () => {
  let build = EMPTY;
  for (const id of AFTERNOON) build = preview.findStep(build, id)?.build ?? build;
  assert.deepEqual(ids(build), ["needle", "needle-2"], "the catalogue's add step buys one more copy every time");
});

test("format 1 to 2: the first purchase names its instance, the repeat waits; a stored library is migrated once", () => {
  const lib = checkPresetLibrary(JSON.parse(JSON.stringify(STORED)));
  assert.ok(lib);
  assert.equal(lib.version, 1, "no format number is format 1");
  const m = migrateLibrary(lib);
  assert.equal(m.migrated, true);
  assert.equal(m.repeats, 1);
  assert.equal(m.library.version, PRESET_FORMAT);
  assert.deepEqual(m.library.presets[0].steps, ["add:needle:needle", CAST_TIME_UP, "add:needle", "stat:weapon:up", BANDWIDTH_UP]);
  assert.deepEqual(m.library.chosen, { sudo: "p1" });
  assert.deepEqual(checkPresetLibrary(JSON.parse(JSON.stringify(m.library))), m.library, "the account stores format 2 as it is");
  assert.equal(migrateLibrary(m.library).migrated, false, "format 2 is left as it is");
  assert.equal(checkPresetLibrary({ ...m.library, version: PRESET_FORMAT + 1 }), null, "a newer format is refused, not misread");
  // A Program the order removed and bought again is a first purchase again; a further copy of format 2 stays.
  assert.deepEqual(migrateSteps(["add:needle", "remove:needle", "add:needle", "add:sweep:sweep", "add:sweep:sweep-2"]), {
    steps: ["add:needle:needle", "remove:needle", "add:needle:needle", "add:sweep:sweep", "add:sweep:sweep-2"],
    repeats: 0,
  });
});

test("entries: a Program purchase buys exactly its instance; an upgrade names its instance and never buys a Program", () => {
  const withNeedle = preview.findStep(EMPTY, "add:needle")?.build as BuildRequest;
  assert.equal(resolveEntry(preview, withNeedle, "add:needle:needle").kind, "held", "held: nothing is bought");
  const second = resolveEntry(preview, withNeedle, "add:needle:needle-2");
  assert.ok(second.kind === "step" && ids(second.step.build).join() === "needle,needle-2", "a further copy only when the entry names it");
  assert.equal(resolveEntry(preview, EMPTY, "add:needle:needle-2").kind, "misfit", "the second copy without the first is not bought as the first");
  assert.equal(resolveEntry(preview, withNeedle, "add:needle").kind, "misfit", "the old form never buys a second copy");
  const first = resolveEntry(preview, EMPTY, "add:needle");
  assert.ok(first.kind === "step" && ids(first.step.build).join() === "needle", "the old form buys the first copy");
  // An upgrade of an instance the build does not hold does not fit; it buys no Program in its place.
  assert.equal(resolveEntry(preview, EMPTY, CAST_TIME_UP).kind, "misfit");
  const twin = preview.findStep(withNeedle, "add:needle")?.build as BuildRequest;
  const up = resolveEntry(preview, twin, CAST_TIME_UP);
  assert.ok(up.kind === "step" && ids(up.step.build).join() === "needle,needle-2");
  const key = (b: BuildRequest, i: number): string | undefined => preview.validate((b.programs ?? [])[i]).program?.key;
  assert.notEqual(key(up.step.build, 0), key(twin, 0), "the named instance changed");
  assert.equal(key(up.step.build, 1), key(twin, 1), "the other copy did not");
});

test("auto-buy plans the migrated order without a second Needle and says what waits", () => {
  const steps = migrateSteps(AFTERNOON).steps;
  const plan = planAutoBuy(preview, EMPTY, steps, 0, 1e9);
  assert.deepEqual(ids(plan.build), ["needle"]);
  assert.deepEqual(plan.skipped, ["add:needle"], "the repeat is passed over, not replaced by anything");
  assert.equal(plan.pointer, steps.length);
  assert.equal(plan.build.augments.weapon, 1);
  // Replayed from the start on the bought build (a lost answer, a reload): the Program is held, nothing is bought.
  assert.deepEqual(ids(planAutoBuy(preview, plan.build, ["add:needle:needle"], 0, 1e9).build), ["needle"]);
  // And the order finds its place behind what was bought, across the repeat it passed over.
  assert.equal(advanceByPurchase(preview, EMPTY, plan.build, steps, 0, same, steps.length), steps.length);
  const problems = checkOrder(preview, steps);
  assert.deepEqual(problems.map((p) => p.index), [2]);
  assert.match(problemNote(problems), /^1 repeat purchase waits for your word \(second copy or remove\)\. Open the editor to fix it; nothing else is bought instead\.$/);
});

test("the editor: a repeat is listed with its reason and kept as a second copy only on the player's word", () => {
  const steps = migrateSteps(AFTERNOON).steps;
  const order = replayOrder(preview, steps);
  assert.equal(order.problems, 1);
  assert.equal(order.steps.length, steps.length, "nothing vanishes from the list");
  assert.match(order.entries[2].problem ?? "", /repeat purchase from an older build order/);
  assert.deepEqual(ids(order.build), ["needle"]);
  const kept = replayOrder(preview, confirmRepeat(steps, 2));
  assert.equal(kept.steps[2], "add:needle:needle-2");
  assert.equal(kept.problems, 0);
  assert.deepEqual(ids(kept.build), ["needle", "needle-2"]);
  assert.equal(kept.entries[2].furtherCopy, true);
  assert.match(kept.entries[2].label, /\(a second copy\)$/);
  // A click on a starter the order holds is recorded as a further copy, in plain words.
  const one = replayOrder(preview, ["add:needle:needle"]);
  const click = appendEntry(preview, one, "add:needle");
  assert.equal(click?.steps[1], "add:needle:needle-2");
  assert.equal(click?.entries[1].furtherCopy, true);
});

test("scripted match: the afternoon order, loaded by today's build, buys one Needle with its upgrades, also after a reload", async () => {
  const clock = new ManualClock();
  let match: LiveMatch | null = null;
  const server = await startServer({ port: 0, log: () => {}, clock, loading: { countdownMs: 0 }, limits: { messagesPerSecond: 100000, messageBurst: 100000 }, hooks: { matchStart: (_room, m) => (match = m) } });
  try {
    const client = await connect(server.wsUrl);
    client.send({ t: "create", mode: "1v1", map: "backstreet" });
    await client.until(() => client.room !== null);
    client.send({ t: "start" });
    await client.until(() => client.running && client.views.length > 0, 15000, "the clock");
    const live = match as unknown as LiveMatch;
    const start = client.start;
    assert.ok(start);
    const player = live.world.players[start.seat];
    const matchPreview = createPreview(start.balance, start.pricing, start.windowTicks, start.mode.teamSize);
    const library = migrateLibrary(checkPresetLibrary(JSON.parse(JSON.stringify(STORED))) ?? assert.fail("stored library")).library;
    const steps = library.presets[0].steps;
    const notices: string[] = [];
    const sent: Command[] = [];
    const controller = (): AutoBuy => new AutoBuy(matchPreview, { name: "Needle carry", steps }, {
      send: (cmd) => {
        sent.push(cmd);
        return client.cmd(cmd);
      },
      notice: (text) => notices.push(text),
      same: (a, b) => matchesPurchase(a, b, matchPreview),
    });
    let auto = controller();
    let messages = client.received.length;
    let views = client.views.length - 1;
    const window = async (): Promise<void> => {
      await client.flush();
      const target = (Math.floor(live.world.tick / live.ctx.windowTicks) + 1) * live.ctx.windowTicks;
      clock.advance(live.ctx.windowTicks * (1000 / 30) + 1);
      await client.until(() => (client.view?.tick ?? -1) >= target, 15000, `view tick ${target}`);
      const now = live.world.tick * (1000 / 30);
      for (; messages < client.received.length; messages++) {
        const msg = client.received[messages].msg;
        if (msg.t === "ack") auto.onAck(msg.n, msg.q);
        else if (msg.t === "error" && msg.n !== undefined) auto.onRefused(msg.n, now);
      }
      for (; views < client.views.length; views++) {
        const v = client.views[views];
        for (const e of v.events) auto.onEvent(e, v.self.credits, now);
        auto.onView(v.self, false, now);
      }
    };
    player.credits = 100000;
    for (let i = 0; i < 8; i++) await window();
    assert.deepEqual(ids(player.build), ["needle"], "one Needle, as the order meant");
    assert.equal(player.build.augments.weapon, 1);
    assert.equal(auto.done, true);
    assert.ok(notices.some((n) => /1 entry does not fit this build, skipped/.test(n)), notices.join(" | "));
    const bought = JSON.stringify(player.build);
    // The page is reloaded in the base with Credits to spare: the new controller finds its place, buys nothing.
    auto = controller();
    for (let i = 0; i < 6; i++) await window();
    assert.equal(JSON.stringify(player.build), bought, "nothing bought twice after a reload");
    assert.equal(auto.done, true);
    assert.equal(sent.length, 1, "one commit in all");
  } finally {
    await server.close();
  }
});
