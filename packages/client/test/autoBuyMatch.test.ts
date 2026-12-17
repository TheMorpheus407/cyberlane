// A scripted match on the real server: a seat with a build order buys it by itself in its base, in bulk and in
// order, through the server's ordinary purchase path; outside the base it waits; a purchase by hand that is the
// next entry moves the order on.
import assert from "node:assert/strict";
import { test } from "node:test";
import type { BuildRequest, Command } from "@cyberlane/protocol";
import { createPreview } from "@cyberlane/sim";
import type { LiveMatch } from "@cyberlane/server";
import { startServer } from "@cyberlane/server";
import { ManualClock } from "../../server/test/clock.ts";
import { connect } from "../../server/test/helpers.ts";
import { AutoBuy } from "../src/presets/autoBuy.ts";
import { planAutoBuy } from "../src/presets/autoBuyPlan.ts";
import { replayOrder } from "../src/presets/orderModel.ts";
import { matchesPurchase } from "../src/shop/purchase.ts";

const TICK_MS = 1000 / 30;
/** The script plays hundreds of windows in a second of real time; the message rate limit is not what it tests. */
const FAST_FORWARD = { messagesPerSecond: 100000, messageBurst: 100000 };
const ORDER = [
  "stat:weapon:up", "stat:fireRate:up", "add:needle", "stat:weapon:up", "stat:integrity:up", "stat:fireRate:up",
  "stat:weapon:up", "stat:mobility:up", "stat:integrity:up", "stat:weapon:up", "stat:fireRate:up", "stat:plating:up",
];

test("scripted match: auto-buy buys the build order in the base, in bulk and in order; by hand and outside the base it keeps its place", async () => {
  const clock = new ManualClock();
  let match: LiveMatch | null = null;
  const serverLog: string[] = [];
  const server = await startServer({ port: 0, log: (line) => serverLog.push(line), clock, loading: { countdownMs: 0 }, limits: FAST_FORWARD, hooks: { matchStart: (_room, m) => (match = m) } });
  let conn: Awaited<ReturnType<typeof connect>> | null = null;
  try {
    const client = await connect(server.wsUrl);
    conn = client;
    client.send({ t: "create", mode: "1v1", map: "backstreet" });
    await client.until(() => client.room !== null);
    client.send({ t: "start" });
    await client.until(() => client.running && client.views.length > 0, 15000, "the clock");
    const live = match as unknown as LiveMatch;
    const start = client.start;
    assert.ok(start);
    const seat = start.seat;
    const player = live.world.players[seat];
    const preview = createPreview(start.balance, start.pricing, start.windowTicks, start.mode.teamSize);
    const same = (a: BuildRequest, b: BuildRequest): boolean => matchesPurchase(a, b, preview);
    const whole = replayOrder(preview, ORDER);
    assert.equal(whole.problems, 0, "every entry of the scripted order exists in the catalogue");

    const sent: Command[] = [];
    const notices: string[] = [];
    const auto = new AutoBuy(preview, { name: "Scripted", steps: ORDER }, {
      send: (cmd) => {
        sent.push(cmd);
        return client.cmd(cmd);
      },
      notice: (text) => notices.push(text),
      same,
    });
    let messages = 0;
    let views = 0;
    /** One command window of the match. */
    const step = async (): Promise<void> => {
      await client.flush();
      // The next window boundary: views leave the server there, whatever tick the clock has reached in between.
      const target = (Math.floor(live.world.tick / live.ctx.windowTicks) + 1) * live.ctx.windowTicks;
      clock.advance(live.ctx.windowTicks * TICK_MS + 1);
      await client.until(() => (client.view?.tick ?? -1) >= target, 15000, `view tick ${target}`);
    };
    /** A window, then everything the server said is handed to auto-buy as the game does. */
    const window = async (): Promise<void> => {
      await step();
      const now = live.world.tick * TICK_MS;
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
    const windows = async (n: number): Promise<void> => {
      for (let i = 0; i < n; i++) await window();
    };
    const boughtPrefix = (): BuildRequest => replayOrder(preview, ORDER.slice(0, auto.progress.bought)).build;

    // 1. The match starts in the base: the entries the wallet pays for are bought at once, together. (The wallet
    //    is filled for three entries, so that the bulk purchase shows whatever the entries cost.)
    player.credits = whole.entries[2].total;
    await step();
    messages = client.received.length;
    views = client.views.length - 1;
    const wallet = client.views[views].self.credits;
    const first = planAutoBuy(preview, { augments: {}, programs: [] }, ORDER, 0, wallet);
    assert.ok(first.bought.length >= 3 && first.bought.length < ORDER.length, `${wallet} Credits pay for several entries, not for all`);
    await windows(4);
    assert.equal(sent.length, 1, "one commit for all of them");
    assert.deepEqual(sent[0], { type: "commit", build: first.build, quote: { revision: 0, cost: first.cost } });
    assert.equal(auto.progress.bought, first.bought.length);
    assert.ok(same(boughtPrefix(), player.build), "the server's build is the order's prefix");
    assert.match(notices[0], /^Auto-buy: .+ · \d+ CR$/);

    // 2. A purchase by hand that is the next entry moves the order on; one that is not leaves it.
    auto.toggle();
    player.credits = 5000;
    const at = auto.progress.bought;
    const next = preview.findStep(player.build, ORDER[at])?.build as BuildRequest;
    client.cmd({ type: "commit", build: next });
    await windows(3);
    assert.equal(auto.progress.bought, at + 1);
    const other = preview.findStep(player.build, "stat:vision:up")?.build as BuildRequest;
    client.cmd({ type: "commit", build: other });
    await windows(3);
    assert.equal(player.build.augments.vision, 1);
    assert.equal(auto.progress.bought, at + 1, "a purchase outside the order leaves it where it was");
    assert.equal(sent.length, 1, "paused: nothing was bought for the player");

    // 3. Outside the base nothing is bought, however full the wallet is.
    const home = { x: client.view?.self.x ?? 0, y: client.view?.self.y ?? 0 };
    const base = start.map.bases.find((b) => b.team === start.team);
    assert.ok(base);
    // The point of the lane just outside the own base: far from where the other side's units meet.
    let out = { x: home.x, y: home.y, d: Infinity };
    const lane = start.map.lanes[0].waypoints;
    for (let i = 0; i + 1 < lane.length; i++) {
      for (let f = 0; f <= 1; f += 0.02) {
        const x = lane[i].x + (lane[i + 1].x - lane[i].x) * f;
        const y = lane[i].y + (lane[i + 1].y - lane[i].y) * f;
        const d = Math.hypot(x - base.x, y - base.y);
        if (d >= base.r + 4 && d < out.d) out = { x, y, d };
      }
    }
    client.cmd({ type: "move", x: out.x, y: out.y });
    for (let i = 0; i < 200 && client.view?.self.canShop; i++) await window();
    assert.equal(client.view?.self.canShop, false, "the Operative left its base");
    auto.toggle();
    player.credits = 100000;
    await windows(4);
    assert.equal(sent.length, 1);
    assert.equal(auto.progress.bought, at + 1);

    // 4. Back in the base the rest of the order is bought in one go.
    client.cmd({ type: "move", x: home.x, y: home.y });
    for (let i = 0; i < 300 && !auto.done; i++) await window();
    assert.equal(auto.done, true);
    assert.equal(sent.length, 2, "one commit for the whole rest");
    const wanted = preview.findStep(whole.build, "stat:vision:up")?.build as BuildRequest;
    assert.ok(same(wanted, player.build), "the build is the whole order plus the purchase made by hand");
    assert.equal(notices.length, 2);
  } catch (err) {
    throw new Error(`${err instanceof Error ? err.message : String(err)}\nconnection closed: ${conn?.closed} (${conn?.closeCode}); errors: ${conn?.errors().join(",")}; last: ${JSON.stringify(conn?.received.at(-1)?.msg).slice(0, 200)}\nserver log:\n${serverLog.slice(-12).join("\n")}`, { cause: err });
  } finally {
    await server.close();
  }
});
