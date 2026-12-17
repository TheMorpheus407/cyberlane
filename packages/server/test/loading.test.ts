import assert from "node:assert/strict";
import { test } from "node:test";
import { startServer } from "../src/index.ts";
import type { LiveMatch } from "../src/index.ts";
import { ManualClock } from "./clock.ts";
import type { TestClient } from "./helpers.ts";
import { connect } from "./helpers.ts";

const quiet = (): void => {};

/** A 2v2 on Backstreet with two humans who do not say `ready` by themselves: Ann on seat 0, Ben on seat 3. */
async function twoHumans(stallMs: number, capMs = 600_000): Promise<{ url: string; clock: ManualClock; a: TestClient; b: TestClient; match: () => LiveMatch; close: () => Promise<void> }> {
  const clock = new ManualClock();
  let live: LiveMatch | null = null;
  const server = await startServer({ port: 0, log: quiet, clock, loading: { stallMs, capMs, countdownMs: 3000 }, hooks: { matchStart: (_room, m) => (live = m) } });
  const a = await connect(server.wsUrl, "Ann", undefined, false);
  a.send({ t: "create", mode: "2v2", map: "backstreet" });
  await a.until(() => a.room !== null);
  const b = await connect(server.wsUrl, "Ben", undefined, false);
  b.send({ t: "join", code: a.room?.code });
  await b.until(() => b.room !== null);
  b.send({ t: "seat", seat: 3 });
  await b.until(() => b.room?.you === 3);
  a.send({ t: "start" });
  await a.until(() => a.loading !== null && b.loading !== null, 5000, "the loading status");
  return {
    url: server.wsUrl,
    clock,
    a,
    b,
    match: () => live as unknown as LiveMatch,
    close: async () => {
      a.close();
      b.close();
      await server.close();
    },
  };
}

test("loading: the clock waits for every human, counts down, and the first wave leaves 26 s after it", async () => {
  const { clock, a, b, match, close } = await twoHumans(60_000);
  try {
    assert.deepEqual(a.loading, { phase: "loading", ms: 60_000, progress: [0, 1, 1, 0], ready: [false, true, true, false] }, "bots are ready at once");
    assert.deepEqual(a.views.map((v) => v.tick), [0], "the start's view arrives at once, to be drawn behind the loading screen");
    const n = a.cmd({ type: "move", x: 40, y: 40 });
    await a.until(() => a.received.some((r) => r.msg.t === "error" && r.msg.n === n && r.msg.code === "notRunning"), 5000, "a command before the clock refused");

    b.send({ t: "loading", progress: 0.4 });
    await a.until(() => a.loading?.progress[3] === 0.4, 5000, "Ben's progress at Ann");
    a.send({ t: "ready" });
    await b.until(() => b.loading?.ready[0] === true, 5000, "Ann ready at Ben");
    // Thirty seconds of loading: the match stands at tick 0 and sends nothing.
    clock.advance(30_000);
    assert.equal(match().world.tick, 0);
    assert.equal(await a.flush(), 0);
    assert.equal(a.loading?.phase, "loading");

    b.send({ t: "ready" });
    await a.until(() => a.loading?.phase === "countdown", 5000, "the countdown");
    assert.equal(a.loading?.ms, 3000);
    clock.advance(2999);
    assert.equal(match().world.tick, 0, "nothing runs during the countdown");
    clock.advance(1);
    await a.until(() => a.running && b.running, 5000, "the clock for both");
    // Bots answer the clock's first view; the humans had it already and get the next window's.
    assert.deepEqual(a.views.map((v) => v.tick), [0]);
    const started = clock.now();
    let firstDrone: number | null = null;
    while (firstDrone === null) {
      clock.advance(100);
      const tick = Math.floor(match().world.tick / 3) * 3;
      await a.until(() => (a.view?.tick ?? -1) >= tick, 30_000, `the view of tick ${tick}`);
      if (a.view?.entities.some((e) => e.kind === "drone")) firstDrone = a.view.tick;
      assert.ok(clock.now() - started < 40_000, "a Drone within 40 s");
    }
    // The wave leaves in the step from tick 780 (26 s); the view of that window, at tick 783, is the first to show it.
    assert.equal(firstDrone, 26 * 30 + 3, "the first wave leaves at 26 s of the match clock, counted from the end of the countdown");
    assert.ok(Math.abs(clock.now() - started - 26_100) <= 100, `seen ${clock.now() - started} ms after the clock started`);
  } finally {
    await close();
  }
});

test("loading: a player whose loading moves on is waited for past the stall time, until it stops", async () => {
  const { clock, a, b, close } = await twoHumans(10_000);
  try {
    a.send({ t: "ready" });
    await b.until(() => b.loading?.ready[0] === true, 5000, "Ann ready");
    for (let step = 1; step <= 5; step++) {
      clock.advance(5000);
      b.send({ t: "loading", progress: step / 10 });
      await a.until(() => a.loading?.progress[3] === step / 10, 5000, `Ben at ${step * 10} %`);
    }
    // 25 s of a large download: still waited for, and at the latest 10 s after Ben's last step the match starts.
    assert.deepEqual({ phase: a.loading?.phase, ms: a.loading?.ms }, { phase: "loading", ms: 10_000 });
    clock.advance(9_999);
    await a.flush();
    assert.equal(a.loading?.phase, "loading");
    clock.advance(1);
    await a.until(() => a.loading?.phase === "countdown", 5000, "the countdown without Ben");
    assert.deepEqual(a.loading?.ready, [true, true, true, false]);
  } finally {
    await close();
  }
});

test("loading: the cap ends the wait even for a player whose loading still moves on", async () => {
  const { clock, a, b, close } = await twoHumans(10_000, 40_000);
  try {
    a.send({ t: "ready" });
    await b.until(() => b.loading?.ready[0] === true, 5000, "Ann ready");
    for (let step = 1; step <= 7; step++) {
      clock.advance(5000);
      b.send({ t: "loading", progress: step / 10 });
      await a.until(() => a.loading?.progress[3] === step / 10, 5000, `Ben at ${step * 10} %`);
    }
    assert.deepEqual({ phase: a.loading?.phase, ms: a.loading?.ms }, { phase: "loading", ms: 5_000 });
    clock.advance(4_999);
    b.send({ t: "loading", progress: 0.8 });
    await a.until(() => a.loading?.progress[3] === 0.8, 5000, "Ben at 80 %");
    assert.equal(a.loading?.phase, "loading");
    clock.advance(1);
    await a.until(() => a.loading?.phase === "countdown", 5000, "the countdown at the cap");
  } finally {
    await close();
  }
});

test("loading: after the stall time the match starts without the player still loading, who joins when done", async () => {
  const { clock, a, b, match, close } = await twoHumans(10_000);
  try {
    a.send({ t: "ready" });
    await b.until(() => b.loading?.ready[0] === true, 5000, "Ann ready");
    clock.advance(10_000);
    await a.until(() => a.loading?.phase === "countdown", 5000, "the countdown without Ben");
    assert.deepEqual(a.loading?.ready, [true, true, true, false]);
    clock.advance(3000);
    await a.until(() => a.running, 5000, "the clock");
    clock.advance(1000 + 10);
    assert.equal(match().world.tick, 30);
    await b.until(() => (b.view?.tick ?? 0) >= 30, 5000, "Ben's views while he still loads");
    b.send({ t: "ready" });
    const n = b.cmd({ type: "stop" });
    await b.until(() => b.received.some((r) => r.msg.t === "ack" && r.msg.n === n), 5000, "Ben plays once loaded");
    assert.deepEqual(b.errors(), []);
  } finally {
    await close();
  }
});

test("loading: a reconnect while the others load is waited for again; one in the countdown keeps the countdown", async () => {
  const { url, clock, a, b, match, close } = await twoHumans(60_000);
  try {
    // Ben is ready, then his page reloads: the new page loads again and the match waits for it.
    b.send({ t: "ready" });
    await a.until(() => a.loading?.ready[3] === true, 5000, "Ben ready");
    b.ws.terminate();
    await a.until(() => a.room?.seats[3].human?.connected === false, 5000, "Ben gone");
    const b2 = await connect(url, "Ben", b.token, false);
    await b2.until(() => b2.start !== null && b2.views.length === 1 && b2.loading !== null, 5000, "start, view and status again");
    assert.equal(b2.start?.seat, 3);
    assert.equal(b2.views[0].tick, 0);
    assert.equal(b2.loading?.ready[3], false, "the new page has not loaded yet");
    a.send({ t: "ready" });
    await a.until(() => a.loading?.ready[0] === true, 5000, "Ann ready");
    clock.advance(5000);
    assert.equal(a.loading?.phase, "loading", "the match waits for Ben's new page");
    b2.send({ t: "ready" });
    await a.until(() => a.loading?.phase === "countdown", 5000, "the countdown");

    // A reconnect in the countdown: the countdown goes on, the new page learns how much of it is left.
    clock.advance(1000);
    b2.ws.terminate();
    await a.until(() => a.room?.seats[3].human?.connected === false, 5000, "Ben gone again");
    const b3 = await connect(url, "Ben", b.token, false);
    await b3.until(() => b3.start !== null && b3.views.length === 1 && b3.loading !== null, 5000, "start, view and status in the countdown");
    assert.deepEqual({ phase: b3.loading?.phase, ms: b3.loading?.ms }, { phase: "countdown", ms: 2000 });
    clock.advance(2000);
    await b3.until(() => b3.running, 5000, "the clock on time");
    clock.advance(110);
    assert.equal(match().world.tick, 3);
    await b3.until(() => b3.view?.tick === 3, 5000, "Ben's next view");
    b2.close();
    b3.close();
  } finally {
    await close();
  }
});
