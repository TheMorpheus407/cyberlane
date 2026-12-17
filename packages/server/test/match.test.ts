import assert from "node:assert/strict";
import { mkdtempSync, readdirSync, readFileSync, rmSync } from "node:fs";
import { tmpdir } from "node:os";
import { join } from "node:path";
import { test } from "node:test";
import { BOT_TYPES } from "@cyberlane/botclient";
import { loadContent, parseLog, replayMatch } from "@cyberlane/league";
import type { PlayerView } from "@cyberlane/protocol";
import { roundDeep } from "@cyberlane/protocol";
import { LiveMatch, startServer } from "../src/index.ts";
import { ManualClock } from "./clock.ts";
import type { TestClient } from "./helpers.ts";
import { connect, sleep } from "./helpers.ts";

const quiet = (): void => {};

// The pace against the machine's real clock (30 ticks and 10 views a second) is measured by `npm run perf` on a quiet
// machine. Here the match clock is the test's own: what the loop does at a given time, whatever the machine's load.
const TICK_MS = 1000 / 30;

/** Ticks of the consecutive windows from `from` to `to`, both included. */
const windowTicks = (from: number, to: number): number[] => Array.from({ length: (to - from) / 3 + 1 }, (_, i) => from + 3 * i);

test("tick: one tick per 1/30 s of the match clock, one view per command window, in order", async () => {
  const clock = new ManualClock();
  let match: LiveMatch | null = null;
  const server = await startServer({ port: 0, log: quiet, clock, loading: { countdownMs: 0 }, hooks: { matchStart: (_room, m) => (match = m) } });
  try {
    const a = await connect(server.wsUrl);
    a.send({ t: "create", mode: "4v4", map: "district" });
    await a.until(() => a.room !== null);
    a.send({ t: "start" });
    await a.until(() => a.running, 30000, "the clock");
    const live = match as LiveMatch | null;
    assert.ok(live, "the match started");
    assert.equal(await a.flush(), 0, "the clock stands still: no tick without it");
    assert.deepEqual(a.views.map((v) => v.tick), [0], "the start sends the view of window 0");

    // Two seconds of the match clock (and half a tick, to stay clear of the boundary): 60 ticks, a view at every
    // third, each once, in order.
    clock.advance(2000 + TICK_MS / 2);
    assert.equal(live.world.tick, 60);
    assert.equal(await a.flush(), 60);
    assert.deepEqual(a.views.map((v) => v.tick), windowTicks(0, 60));
    assert.deepEqual(a.views.map((v) => v.window), windowTicks(0, 60).map((t) => t / 3), "the window number of every view");
    assert.equal(live.stats.windows, 21);

    // Just short of the next tick nothing happens; past it, one tick; the window's view comes with its third tick.
    clock.advance(TICK_MS / 2 - 1);
    assert.equal(live.world.tick, 60);
    clock.advance(2);
    assert.equal(live.world.tick, 61);
    clock.advance(TICK_MS);
    assert.equal(live.world.tick, 62);
    assert.equal(await a.flush(), 62);
    assert.equal(a.view?.tick, 60, "no view inside a window");
    clock.advance(TICK_MS);
    assert.equal(await a.flush(), 63);
    assert.deepEqual(a.views.map((v) => v.tick), windowTicks(0, 63));
    assert.equal(live.stats.lateResets, 0);
    a.close();
  } finally {
    await server.close();
  }
});

test("tick: a stalled process catches up four ticks at a time, and a backlog over 250 ms is dropped", async () => {
  const clock = new ManualClock();
  let match: LiveMatch | null = null;
  const server = await startServer({ port: 0, log: quiet, clock, loading: { countdownMs: 0 }, hooks: { matchStart: (_room, m) => (match = m) } });
  try {
    const a = await connect(server.wsUrl);
    a.send({ t: "create", mode: "1v1", map: "backstreet" });
    await a.until(() => a.room !== null);
    a.send({ t: "start" });
    await a.until(() => a.running, 30000, "the clock");
    const live = match as LiveMatch | null;
    assert.ok(live, "the match started");

    // (Times stay clear of the tick boundaries at multiples of 33.3 ms.)
    // Nothing ran for 110 ms: the three ticks that fell due are made up at once.
    clock.stall(110);
    assert.equal(live.world.tick, 3);
    // 200 ms more: six ticks are due; four at once, the other two right after (the loop schedules itself at once).
    clock.stall(200);
    assert.equal(live.world.tick, 9);
    assert.equal(live.stats.lateResets, 0);
    // A second more: four ticks, then the backlog is dropped and the clock counts on from now.
    clock.stall(1000);
    assert.equal(live.world.tick, 13);
    assert.equal(live.stats.lateResets, 1);
    clock.advance(TICK_MS + 1);
    assert.equal(live.world.tick, 14);
    clock.advance(1000);
    assert.equal(live.world.tick, 44);
    assert.equal(live.stats.lateResets, 1);
    // Whatever the pace, the client gets the view of every window once, in order.
    assert.equal(await a.flush(), 44);
    assert.deepEqual(a.views.map((v) => v.tick), windowTicks(0, 42));
    a.close();
  } finally {
    await server.close();
  }
});

/**
 * Moves the test's match clock a second at a time until `pred` holds for what the client has received; fails after
 * `seconds` seconds of match time with `what`. Waits on the server's streamed views instead of pinging every
 * simulated second, because a ManualClock match runs hundreds of times faster than real time and would otherwise
 * exhaust the connection's real-time message rate limit.
 */
async function playUntil(clock: ManualClock, live: LiveMatch, a: TestClient, pred: () => boolean, seconds: number, what: string): Promise<void> {
  const step = live.ctx.windowTicks;
  for (let s = 0; !pred(); s++) {
    if (s >= seconds) throw new Error(`no ${what} within ${seconds} s of match time`);
    clock.advance(1000);
    // A match that ended between two window boundaries sends one last view of its final tick: wait for that one.
    const targetTick = live.winnerName !== null ? live.world.tick : Math.floor(live.world.tick / step) * step;
    await a.until(() => (a.view?.tick ?? -1) >= targetTick || a.view?.winner != null, 30000, `views at tick ${targetTick}`);
  }
}

test("match: a human against a bot plays to a destroyed Core; acks, final view, and the log replays exactly", async () => {
  const logDir = mkdtempSync(join(tmpdir(), "cyberlane-server-"));
  // The match clock is the test's: the match runs as fast as the machine allows, and how long that takes does not
  // matter (at 120 times real time with a 60 s deadline a loaded machine came within 5 s of failing).
  const clock = new ManualClock();
  let match: LiveMatch | null = null;
  const server = await startServer({ port: 0, log: quiet, clock, loading: { countdownMs: 0 }, logDir, seed: 4242, hooks: { matchStart: (_room, m) => (match = m) } });
  try {
    const a = await connect(server.wsUrl, "Idle");
    a.send({ t: "create", mode: "1v1", map: "backstreet" });
    await a.until(() => a.room !== null);
    a.send({ t: "start" });
    await a.until(() => a.running, 30000, "the clock");
    const live = match as LiveMatch | null;
    assert.ok(live, "the match started");
    // A few commands of every kind, including ones the core refuses, then the human stands in the base.
    const n1 = a.cmd({ type: "move", x: 60, y: 42 });
    const n2 = a.cmd({ type: "attack", target: 999 });
    const n3 = a.cmd({ type: "commit", build: { augments: { weapon: 1 } } });
    const n4 = a.cmd({ type: "stop" });
    await a.until(() => a.count("ack") >= 4, 30000, "acks");
    const acks = a.received.filter((r) => r.msg.t === "ack").map((r) => r.msg as { n: number; w: number; q: number });
    assert.deepEqual(
      acks.map((x) => x.n),
      [n1, n2, n3, n4],
    );
    for (const ack of acks) assert.ok(ack.w >= 0 && ack.q >= 0);
    await playUntil(clock, live, a, () => a.views.some((v) => v.events.some((e) => e.type === "rejected" && e.reason === "notVisible")), 5, "rejection of a made-up handle");
    await playUntil(clock, live, a, () => a.view?.winner !== null && a.view?.winner !== undefined, 90 * 60, "end of the match");
    const last = a.view as PlayerView;
    assert.equal(last.winner, "B", "the bot beats a player who stands still");
    assert.ok(last.events.some((e) => e.type === "matchEnd"));
    await a.until(() => a.room?.state === "lobby" && a.room.lastWinner === "B", 5000, "room back in the lobby");

    const files = readdirSync(logDir).filter((f) => f.endsWith(".log.jsonl"));
    assert.equal(files.length, 1);
    assert.match(files[0], /^backstreet-1v1-[A-Z]{4}-\d{8}-\d{6}-seed4242\.log\.jsonl$/);
    const log = parseLog(readFileSync(join(logDir, files[0]), "utf8"));
    assert.equal(log.header.seed, 4242);
    assert.equal(log.end.winner, "B");
    assert.equal(log.end.aborted, false);
    assert.ok(log.windows.some((w) => (w.c ?? []).some(([seat]) => seat === 0)), "the human's commands are in the log");
    const replay = replayMatch(loadContent("backstreet", "1v1"), log);
    assert.deepEqual(replay.problems, []);
    assert.equal(replay.ok, true);
    assert.equal(replay.winner, "B");
    a.close();
  } finally {
    await server.close();
    rmSync(logDir, { recursive: true, force: true });
  }
});

test("match: an aborted match completes its window, so its log replays too", async () => {
  const logDir = mkdtempSync(join(tmpdir(), "cyberlane-server-"));
  const clock = new ManualClock();
  const server = await startServer({ port: 0, log: quiet, clock, loading: { countdownMs: 0 }, logDir });
  try {
    const a = await connect(server.wsUrl);
    a.send({ t: "create", mode: "4v4", map: "district" });
    await a.until(() => a.room !== null);
    a.send({ t: "start" });
    await a.until(() => a.running, 30000, "the clock");
    // Twenty seconds of match time and half a window more: the commands and the leave come inside window 200.
    clock.advance(20000 + 1.5 * TICK_MS);
    assert.equal(await a.flush(), 601);
    a.cmd({ type: "move", x: 40, y: 60 });
    a.cmd({ type: "move", x: 41, y: 61 });
    await a.until(() => a.count("ack") >= 2, 30000, "acks");
    a.send({ t: "leave" });
    await a.until(() => a.last("lobby") !== undefined, 5000, "left");
    await sleep(20);
    const files = readdirSync(logDir);
    assert.equal(files.length, 1);
    const log = parseLog(readFileSync(join(logDir, files[0]), "utf8"));
    assert.equal(log.end.aborted, true);
    assert.equal(log.end.tick % 3, 0, "stopped on a window boundary");
    const replay = replayMatch(loadContent("district", "4v4"), log);
    assert.deepEqual(replay.problems, []);
    a.close();
  } finally {
    await server.close();
    rmSync(logDir, { recursive: true, force: true });
  }
});

test("reconnect: the same token lands on the same seat with a full view; another token does not", async () => {
  const server = await startServer({ port: 0, log: quiet, speed: 3 });
  try {
    const a = await connect(server.wsUrl, "Ann");
    a.send({ t: "create", mode: "2v2", map: "backstreet" });
    await a.until(() => a.room !== null);
    const b = await connect(server.wsUrl, "Ben");
    b.send({ t: "join", code: a.room?.code });
    await b.until(() => b.room !== null);
    b.send({ t: "seat", seat: 3 });
    await b.until(() => b.room?.you === 3);
    a.send({ t: "start" });
    await b.until(() => b.views.length > 3, 5000, "b plays");
    const token = b.token;
    b.ws.terminate();
    await a.until(() => a.room?.seats[3].human?.connected === false, 5000, "a sees b disconnected");
    const tickGone = a.view?.tick ?? 0;

    const b2 = await connect(server.wsUrl, "Ben", token);
    assert.equal(b2.token, token);
    await b2.until(() => b2.start !== null, 5000, "start again");
    assert.equal(b2.start?.seat, 3);
    await b2.until(() => b2.views.length > 0, 5000, "views again");
    const firstView = b2.received.find((r) => r.msg.t === "view");
    assert.equal((firstView?.msg as { key: boolean }).key, true, "the first view after a reconnect is complete");
    assert.equal(b2.view?.seat, 3);
    assert.ok((b2.view?.tick ?? 0) > tickGone);
    const n = b2.cmd({ type: "move", x: 200, y: 42 });
    await b2.until(() => b2.received.some((r) => r.msg.t === "ack" && r.msg.n === n), 5000, "ack after reconnect");
    await a.until(() => a.room?.seats[3].human?.connected === true, 5000, "a sees b back");

    const stranger = await connect(server.wsUrl, "Eve", "x".repeat(24));
    assert.notEqual(stranger.token, token);
    stranger.cmd({ type: "stop" });
    await stranger.until(() => stranger.errors().includes("notInRoom"), 5000, "a made-up token is a new session");
    a.close();
    b2.close();
    stranger.close();
  } finally {
    await server.close();
  }
});

test("bots: a server-side bot receives the canonical wire view a remote client reconstructs", () => {
  const seen: PlayerView[] = [];
  BOT_TYPES.spy = () => ({
    onWindow(view) {
      seen.push(view);
      return [{ type: "move", x: 60, y: 42 }];
    },
  });
  try {
    const match = new LiveMatch({
      content: loadContent("backstreet", "1v1"),
      seed: 1,
      seats: [
        { kind: "bot", bot: "spy", lane: "mid" },
        { kind: "bot", bot: "laner", lane: "mid" },
      ],
    });
    match.start();
    match.advance(300);
    match.stop();
    assert.ok(seen.length >= 100);
    for (const view of seen) {
      assert.equal(JSON.stringify(roundDeep(view)), JSON.stringify(view), "numbers are rounded like on the wire");
      for (let i = 1; i < view.entities.length; i++) assert.ok(view.entities[i - 1].id < view.entities[i].id, "sorted by handle like on the wire");
    }
    assert.ok(match.stats.commands > 50);
  } finally {
    delete BOT_TYPES.spy;
  }
});
