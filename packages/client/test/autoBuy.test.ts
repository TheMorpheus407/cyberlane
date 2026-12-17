// Auto-buy: the plan (pure), and the controller against the rules core's own purchase path.
import assert from "node:assert/strict";
import { test } from "node:test";
import type { BuildRequest, Command, ViewEvent } from "@cyberlane/protocol";
import { commitBuild, createPreview } from "@cyberlane/sim";
import { privateEvents, run, scene, send, view } from "../../sim/test/helpers.ts";
import { AutoBuy } from "../src/presets/autoBuy.ts";
import { advanceByPurchase, planAutoBuy, purchaseNotice } from "../src/presets/autoBuyPlan.ts";
import { matchesPurchase } from "../src/shop/purchase.ts";

// No passive income, so that the wallets below hold exactly what the tests put into them.
const still = () => scene({ balance: { credits: { passivePerSecond: 0 } } });
const base = still();
const preview = createPreview(base.ctx.balance, base.ctx.pricingData, base.ctx.windowTicks, base.ctx.teamSize);
const EMPTY: BuildRequest = { augments: {}, programs: [] };
/** A step up of the Needle the catalogue offers once it is bought (which one does not matter here). */
const NEEDLE_UP = ((): string => {
  const withNeedle = preview.findStep(EMPTY, "add:needle")?.build as BuildRequest;
  const step = preview.programCatalogue(withNeedle, "needle")?.steps.find((s) => s.direction === "up" && s.kind === "param");
  assert.ok(step, "the Needle has a parameter step up");
  return step.id;
})();
const ORDER = ["stat:weapon:up", "add:needle", "stat:weapon:up", NEEDLE_UP, "stat:fireRate:up"];
const same = (a: BuildRequest, b: BuildRequest): boolean => matchesPurchase(a, b, preview);

function costs(steps: readonly string[]): number[] {
  let build = EMPTY;
  return steps.map((id) => {
    const step = preview.findStep(build, id);
    assert.ok(step, id);
    build = step.build;
    return step.cost;
  });
}

test("plan: the longest prefix the wallet pays for, in order, as one build", () => {
  const c = costs(ORDER);
  const none = planAutoBuy(preview, EMPTY, ORDER, 0, c[0] - 1);
  assert.deepEqual([none.bought.length, none.pointer, none.cost, none.needs], [0, 0, 0, c[0]]);
  const two = planAutoBuy(preview, EMPTY, ORDER, 0, c[0] + c[1] + c[2] - 1);
  assert.deepEqual(two.bought.map((b) => b.id), ORDER.slice(0, 2));
  assert.deepEqual([two.pointer, two.cost, two.needs], [2, c[0] + c[1], c[0] + c[1] + c[2]]);
  assert.equal(two.build.augments.weapon, 1);
  assert.equal(two.build.programs?.length, 1);
  assert.equal(two.cost, preview.price(two.build) - preview.price(EMPTY), "the plan's cost is the price difference of the builds");
  const all = planAutoBuy(preview, EMPTY, ORDER, 0, 1e6);
  assert.deepEqual([all.pointer, all.needs, all.build.augments.weapon], [ORDER.length, null, 2]);
  const rest = planAutoBuy(preview, two.build, ORDER, two.pointer, 1e6);
  assert.ok(same(rest.build, all.build), "bought in two goes ends at the same build");
  assert.equal(rest.cost + two.cost, all.cost);
});

test("plan: entries the catalogue does not offer for the build at hand are passed over and named", () => {
  const plan = planAutoBuy(preview, EMPTY, [NEEDLE_UP, "stat:weapon:down", "stat:nothing:up", "stat:weapon:up"], 0, 1e6);
  assert.deepEqual(plan.skipped, [NEEDLE_UP, "stat:weapon:down", "stat:nothing:up"]);
  assert.deepEqual(plan.bought.map((b) => b.id), ["stat:weapon:up"]);
  assert.equal(plan.pointer, 4);
});

test("a purchase by hand that is the next entry moves the order on; any other leaves it", () => {
  const next = preview.findStep(EMPTY, ORDER[0])?.build as BuildRequest;
  assert.equal(advanceByPurchase(preview, EMPTY, next, ORDER, 0, same), 1);
  const two = preview.findStep(next, ORDER[1])?.build as BuildRequest;
  assert.equal(advanceByPurchase(preview, EMPTY, two, ORDER, 0, same), 2, "two entries bought by hand in one go");
  const other = preview.findStep(EMPTY, "stat:integrity:up")?.build as BuildRequest;
  assert.equal(advanceByPurchase(preview, EMPTY, other, ORDER, 0, same), 0);
  assert.equal(advanceByPurchase(preview, next, EMPTY, ORDER, 1, same), 1, "selling does not move it");
});

test("the notice names what was bought and counts repeats", () => {
  const plan = planAutoBuy(preview, EMPTY, ORDER, 0, 1e6);
  const [weapon, needle, , upgrade, fireRate] = plan.bought.map((b) => b.label);
  assert.equal(upgrade.startsWith(`${needle}: `), true, "a Program step is named with its Program");
  assert.equal(purchaseNotice(plan.bought, plan.cost), `Auto-buy: ${weapon} ×2, ${needle}, ${upgrade}, ${fireRate} · ${plan.cost} CR`);
  const many = Array.from({ length: 6 }, (_, i) => ({ id: `s${i}`, label: `Step ${i}`, cost: 1 }));
  assert.equal(purchaseNotice(many, 6), "Auto-buy: Step 0, Step 1, Step 2, Step 3 +2 more · 6 CR");
});

/** A seat of a core match played by the controller: commands go into the core, its private events come back. */
function seatWithAutoBuy(steps: readonly string[]) {
  const s = still();
  const notices: string[] = [];
  const sent: Command[] = [];
  let n = 0;
  let clock = 0;
  const acks: [number, number][] = [];
  const auto = new AutoBuy(preview, { name: "Test", steps }, {
    send: (cmd) => {
      sent.push(cmd);
      assert.equal(send(s, 0, cmd), true);
      // The acknowledgement comes after the command went out, as over the wire. The core numbers a seat's
      // commands from 0; the helper scene sends nothing else for this seat.
      acks.push([n, sent.length - 1]);
      return n++;
    },
    notice: (text) => notices.push(text),
    same,
  });
  const window = (shopBusy = false): void => {
    for (const [command, seq] of acks.splice(0)) auto.onAck(command, seq);
    // Two command windows: a command sent after the last call is applied at the boundary in the middle, and its
    // answers are still there at the end.
    run(s, 2 * s.ctx.windowTicks);
    clock += 300;
    // The private events of the window that just ended, in the order the core emitted them.
    for (const type of ["rejected", "quote"]) {
      for (const e of privateEvents(s, 0, type)) auto.onEvent(e as unknown as ViewEvent, s.world.players[0].credits, clock);
    }
    auto.onView(view(s, 0).self, shopBusy, clock);
  };
  return { s, auto, notices, sent, window, player: s.world.players[0], advance: (ms: number) => (clock += ms) };
}

test("match: in the base the order is bought in bulk, in order, as income allows, through the core's commit", () => {
  const c = costs(ORDER);
  const { auto, notices, sent, window, player } = seatWithAutoBuy(ORDER);
  player.credits = c[0] + c[1];
  window();
  assert.equal(sent.length, 1, "one commit for the two entries the wallet pays for");
  assert.deepEqual(sent[0], { type: "commit", build: planAutoBuy(preview, EMPTY, ORDER, 0, c[0] + c[1]).build, quote: { revision: 0, cost: c[0] + c[1] } });
  window();
  assert.deepEqual(auto.progress, { bought: 2, total: ORDER.length });
  assert.equal(player.build.augments.weapon, 1);
  assert.deepEqual(player.build.programs.map((p) => p.id), ["needle"]);
  assert.match(notices.at(-1) ?? "", new RegExp(`^Auto-buy: .+, .+ · ${c[0] + c[1]} CR$`));
  const before = player.credits;
  window();
  window();
  assert.equal(sent.length, 1, "nothing is sent while the wallet is short of the next entry");
  player.credits = before + c[2] + c[3] + c[4];
  window();
  window();
  assert.equal(auto.done, true);
  assert.equal(sent.length, 2);
  assert.deepEqual([player.build.augments.weapon, player.build.augments.fireRate], [2, 1]);
  assert.equal(player.credits, before, "the wallet paid exactly the three entries");
});

test("match: paused or with a purchase by hand under way nothing is bought; outside the base it waits", () => {
  const c = costs(ORDER);
  const { s, auto, sent, window, player } = seatWithAutoBuy(ORDER);
  player.credits = c[0];
  auto.toggle();
  window();
  assert.equal(sent.length, 0);
  auto.toggle();
  window(true);
  assert.equal(sent.length, 0, "the hand's purchase goes first");
  const self = view(s, 0).self;
  auto.onView({ ...self, canShop: false }, false, 10_000);
  assert.equal(sent.length, 0);
  window();
  assert.equal(sent.length, 1);
});

test("match: a refusal leaves the order where it was and is retried after a pause, not every window", () => {
  const c = costs(ORDER);
  const { auto, sent, window, player, advance } = seatWithAutoBuy(ORDER);
  player.credits = c[0];
  window();
  assert.equal(sent.length, 1);
  // The wallet is emptied before the window ends: the core refuses the commit.
  player.credits = 0;
  window();
  assert.deepEqual(auto.progress.bought, 0);
  player.credits = c[0];
  window();
  window();
  assert.equal(sent.length, 1, "no new attempt during the pause");
  advance(2000);
  window();
  assert.equal(sent.length, 2);
  window();
  assert.equal(auto.progress.bought, 1);
});

test("match: a purchase by hand in the same moment is never overwritten", () => {
  const c = costs(ORDER);
  const { s, auto, sent, window, player } = seatWithAutoBuy(ORDER);
  player.credits = c[0] + 500;
  window();
  assert.equal(sent.length, 1);
  // The hand's purchase reaches the core first: the build revision moves on before the bound commit applies.
  const hand = preview.findStep(EMPTY, "stat:integrity:up")?.build as BuildRequest;
  assert.equal(commitBuild(s.ctx, s.world, 0, hand).ok, true);
  window();
  assert.equal(player.build.augments.integrity, 1, "the hand's purchase stands");
  assert.equal(player.build.augments.weapon ?? 0, 0, "the stale plan was refused");
  assert.equal(auto.progress.bought, 0);
});

test("core: a bulk commit of a prefix costs exactly what its entries cost one by one", () => {
  const c = costs(ORDER);
  const total = c.reduce((a, b) => a + b, 0);
  const bulk = still();
  bulk.world.players[0].credits = total;
  const plan = planAutoBuy(preview, EMPTY, ORDER, 0, total);
  const quote = commitBuild(bulk.ctx, bulk.world, 0, plan.build, { revision: 0, cost: plan.cost });
  assert.deepEqual([quote.ok, quote.cost, bulk.world.players[0].credits], [true, total, 0]);

  const single = still();
  single.world.players[0].credits = total;
  let build = EMPTY;
  ORDER.forEach((id, i) => {
    build = preview.findStep(build, id)?.build as BuildRequest;
    const q = commitBuild(single.ctx, single.world, 0, build, { revision: i, cost: c[i] });
    assert.deepEqual([q.ok, q.cost], [true, c[i]], id);
  });
  assert.equal(single.world.players[0].credits, 0);
  assert.equal(single.world.players[0].price, bulk.world.players[0].price);
  assert.ok(same(single.world.players[0].build, bulk.world.players[0].build));
});

test("match: a controller that starts on a build already holding the order's first entries goes on behind them", () => {
  const c = costs(ORDER);
  const first = seatWithAutoBuy(ORDER);
  first.player.credits = c[0] + c[1];
  first.window();
  first.window();
  assert.equal(first.auto.progress.bought, 2);
  // The page was reloaded: a new controller meets the build the first one bought.
  const again = new AutoBuy(preview, { name: "Test", steps: ORDER }, { send: () => assert.fail("nothing is bought twice"), notice: () => {}, same });
  again.onView(view(first.s, 0).self, false, 0);
  assert.equal(again.progress.bought, 2);
});
