// The client's prediction and interpolation against the real rules core, with simulated time and latency:
// a 60 Hz client, a 30 Hz server with 3-tick windows, 25 ms one way. No browser needed: predictor and timeline
// take their clocks as arguments.
import assert from "node:assert/strict";
import { test } from "node:test";
import { loadContent } from "@cyberlane/league";
import { wireView } from "@cyberlane/protocol";
import type { EntityView, PlayerView } from "@cyberlane/protocol";
import { buildPlayerView, createContext, createWorld, step, submitCommand } from "@cyberlane/sim";
import { Nav } from "../src/game/nav.ts";
import { Predictor } from "../src/game/predict.ts";
import { interpolate, Timeline } from "../src/game/timeline.ts";

interface Sim {
  run(untilMs: number, onFrame?: (ms: number) => void): void;
  click(ms: number, x: number, y: number): void;
  predictor: Predictor;
  timeline: Timeline;
  server(): { x: number; y: number };
  /** The server takes the Operative to a place and ends its order, as the Uplink's arrival does. */
  relocate(x: number, y: number): void;
  firstMoveFrameMs: number;
}

function setup(latencyMs: number): Sim {
  const content = loadContent("backstreet", "1v1");
  const ctx = createContext(content.map, content.balance, content.mode);
  const world = createWorld(ctx, 1);
  const nav = new Nav(ctx.map, ctx.balance, "A");
  const predictor = new Predictor(nav);
  const timeline = new Timeline(30, ctx.windowTicks);
  const inbox: { at: number; view?: PlayerView; ack?: { n: number; applies: number; seq: number } }[] = [];
  const toServer: { at: number; n: number; x: number; y: number }[] = [];
  let serverMs = 0;
  let clickedAt = -1;
  let nextN = 0;
  let clickX = 0;
  let clickY = 0;
  const sim: Sim = {
    predictor,
    timeline,
    firstMoveFrameMs: -1,
    server: () => {
      const e = world.byId.get(world.players[0].entityId);
      return { x: e?.x ?? 0, y: e?.y ?? 0 };
    },
    relocate(x, y) {
      const e = world.byId.get(world.players[0].entityId);
      if (!e) return;
      e.x = e.prevX = x;
      e.y = e.prevY = y;
      e.path = [];
      e.pathIdx = 0;
      e.order = 0;
    },
    click(ms, x, y) {
      clickedAt = ms;
      clickX = x;
      clickY = y;
    },
    run(untilMs, onFrame) {
      for (let ms = serverMs; ms <= untilMs; ms += 1000 / 60) {
        // Server: ticks up to this moment, commands that have arrived, a view at every window boundary.
        while (world.tick < Math.floor((ms * 30) / 1000)) {
          for (let i = toServer.length - 1; i >= 0; i--) {
            const c = toServer[i];
            if (c.at > (world.tick * 1000) / 30) continue;
            toServer.splice(i, 1);
            const env = submitCommand(ctx, world, 0, { type: "move", x: c.x, y: c.y });
            if (env) inbox.push({ at: (world.tick * 1000) / 30 + latencyMs, ack: { n: c.n, applies: (env.window + 1) * ctx.windowTicks, seq: env.seq } });
          }
          step(ctx, world);
          if (world.tick % ctx.windowTicks === 0) {
            const { snapshot, events } = wireView(buildPlayerView(ctx, world, 0));
            inbox.push({ at: (world.tick * 1000) / 30 + latencyMs, view: { ...snapshot, events } });
          }
        }
        // Client frame: deliveries, the click, prediction.
        inbox.sort((a, b) => a.at - b.at);
        while (inbox.length > 0 && inbox[0].at <= ms) {
          const m = inbox.shift() as (typeof inbox)[number];
          if (m.view) {
            timeline.push(m.view, m.at);
            predictor.onView(m.view);
          }
          if (m.ack) predictor.ack(m.ack.n, m.ack.applies, m.ack.seq);
        }
        const before = { x: predictor.visualX, y: predictor.visualY };
        if (clickedAt >= 0 && ms >= clickedAt) {
          const n = nextN++;
          predictor.issueMove(n, clickX, clickY, timeline.now(ms));
          toServer.push({ at: ms + latencyMs, n, x: clickX, y: clickY });
          clickedAt = -1;
          predictor.update(timeline.now(ms), 1000 / 60, () => null);
          if (Math.hypot(predictor.visualX - before.x, predictor.visualY - before.y) > 0 && sim.firstMoveFrameMs < 0) sim.firstMoveFrameMs = ms;
        } else {
          predictor.update(timeline.now(ms), 1000 / 60, () => null);
        }
        onFrame?.(ms);
        serverMs = ms + 1000 / 60;
      }
    },
  };
  return sim;
}

test("prediction: the own Operative moves in the frame of the click and ends where the server does", () => {
  const sim = setup(25);
  sim.run(1000);
  const start = sim.server();
  const goal = { x: start.x + 12, y: start.y };
  sim.click(1003, goal.x, goal.y);
  let gapDuringMove = 0;
  sim.run(1100, (ms) => {
    if (ms > 1003) gapDuringMove = Math.max(gapDuringMove, Math.hypot(sim.predictor.x - sim.server().x, sim.predictor.y - sim.server().y));
  });
  assert.ok(sim.firstMoveFrameMs >= 1003 && sim.firstMoveFrameMs < 1003 + 17, "moves in the first frame after the click");
  sim.run(5000);
  const end = sim.server();
  assert.ok(Math.hypot(end.x - goal.x, end.y - goal.y) < 0.05, "the server arrived");
  assert.ok(Math.hypot(sim.predictor.visualX - end.x, sim.predictor.visualY - end.y) < 0.02, "prediction and server agree at rest");
  // The bound is a fiftieth of a second of walking: 0.1 m at the regulation 5 m/s, twice that inside the own
  // base, where the sortie doubles the speed (balance round 3).
  const band = 0.02 * sim.predictor.speed * 30;
  assert.ok(sim.predictor.stats.largest < band, `no rubber band on a free route (largest correction ${sim.predictor.stats.largest.toFixed(3)} m, bound ${band.toFixed(2)})`);
  // The lead: while walking, the prediction is ahead of the server by about the time the command waited, never more
  // than one window plus the round trip at 5 m/s.
  assert.ok(gapDuringMove < (100 + 50 + 34) * 0.005 + 0.1, `lead stays small (${gapDuringMove.toFixed(2)} m)`);
});

test("prediction: a teleport in the middle of a walk ends the walk, the drawn Operative stands where the server put it", () => {
  // A jump of about four metres is still eased by the correction; one of about ten is shown as a jump.
  for (const walkedMs of [800, 2000]) {
    const sim = setup(25);
    sim.run(1000);
    const home = sim.server();
    // Far enough to be still walking after two seconds at the sortie's double speed out of the base.
    sim.click(1003, home.x + 28, home.y);
    sim.run(1000 + walkedMs);
    assert.ok(sim.predictor.moving, "walking when the teleport comes");
    sim.relocate(home.x, home.y);
    // Once the view with the jump is in and eased, nothing moves: no walking back along the old route between views.
    let drift = 0;
    sim.run(1000 + walkedMs + 2000, (ms) => {
      if (ms > 1000 + walkedMs + 600) drift = Math.max(drift, Math.hypot(sim.predictor.visualX - home.x, sim.predictor.visualY - home.y));
    });
    assert.ok(drift < 0.05, `after ${walkedMs} ms of walking: stands at the arrival point (drifted ${drift.toFixed(2)} m)`);
    assert.equal(sim.predictor.moving, false);
    assert.equal(sim.predictor.mode, "idle");
  }
});

test("prediction: spam clicks converge without large corrections", () => {
  const sim = setup(40);
  sim.run(800);
  const s = sim.server();
  const pts = [
    [6, 3],
    [-4, 5],
    [8, -2],
    [2, 6],
    [-6, -3],
    [10, 0],
  ];
  let t = 810;
  for (const [dx, dy] of pts) {
    sim.click(t, s.x + dx, s.y + dy);
    sim.run(t + 90);
    t += 95;
  }
  sim.run(6000);
  const end = sim.server();
  assert.ok(Math.hypot(sim.predictor.visualX - end.x, sim.predictor.visualY - end.y) < 0.02);
  assert.ok(sim.predictor.stats.largest < 0.6, `largest correction ${sim.predictor.stats.largest.toFixed(3)} m`);
});

test("interpolation: other units are drawn between two views, 1.5 windows back", () => {
  const sim = setup(25);
  let checked = 0;
  sim.run(20000, (ms) => {
    if (ms < 15000) return;
    const tl = sim.timeline;
    const rt = tl.renderTick(ms);
    const ip = tl.at(rt);
    if (!ip || !ip.b) return;
    assert.ok(ip.a.tick <= rt + 1e-9 && rt <= ip.b.tick + 1e-9, "render time lies between the two views");
    assert.ok(tl.now(ms) - rt === tl.delay);
    for (const s of interpolate(ip)) {
      const b: EntityView | undefined = ip.b.entities.find((e) => e.id === s.e.id);
      const a: EntityView | undefined = ip.a.entities.find((e) => e.id === s.e.id);
      if (a && b) {
        assert.ok(Math.min(a.x, b.x) - 1e-9 <= s.x && s.x <= Math.max(a.x, b.x) + 1e-9);
        checked++;
      }
    }
  });
  assert.ok(checked > 100);
});

test("a target's meter changes at contact even when the snapshot midpoint comes later", () => {
  const sim = setup(25);
  sim.run(800);
  const view = sim.timeline.latest!;
  const target = view.entities.find(e => e.kind === "operative")!;
  const a = { ...view, tick: 10, entities: [target] };
  const b: PlayerView = { ...a, tick: 13, entities: [{ ...target, integrity: target.integrity - 50 }],
    events: [{ type: "damage", tick: 11, attacker: null, target: target.id, amount: 50, damageType: "kinetic", sourceKind: "structure" }] };
  assert.equal(interpolate({ a, b, f: 0.3 })[0].e.integrity, target.integrity);
  assert.equal(interpolate({ a, b, f: 1/3 })[0].e.integrity, target.integrity - 50);
});

test("timeline: the start's view comes before the clock; the countdown puts tick 0 on its end, and nothing reads below 0", () => {
  const content = loadContent("backstreet", "1v1");
  const ctx = createContext(content.map, content.balance, content.mode);
  const world = createWorld(ctx, 1);
  const tl = new Timeline(30, ctx.windowTicks);
  tl.push(buildPlayerView(ctx, world, 0), 1000);
  assert.equal(tl.now(11_000), 300, "while the match loads, the estimate runs on from the start's view");
  tl.anchor(0, 14_000);
  assert.equal(tl.now(12_000), 0, "in the countdown the clock stands at 0");
  assert.equal(tl.now(14_000), 0);
  assert.equal(tl.now(15_000), 30);
  for (let i = 0; i < ctx.windowTicks; i++) step(ctx, world);
  tl.push(buildPlayerView(ctx, world, 0), 14_120);
  const now = tl.now(14_120);
  assert.ok(now > 3 && now < 4, `the first window's view keeps the anchored clock (${now.toFixed(2)})`);
});

test("prediction: consecutive post-teleport views in one slow frame never overshoot or double-apply the jump", () => {
  const content = loadContent("backstreet", "1v1");
  const ctx = createContext(content.map, content.balance, content.mode);
  const world = createWorld(ctx, 1);
  const nav = new Nav(ctx.map, ctx.balance, "A");
  const predictor = new Predictor(nav);

  const e = world.byId.get(world.players[0].entityId);
  assert.ok(e);
  const startX = e.x;
  const startY = e.y;

  // Initial view at lane position, then update() records history at tick 30.
  e.x = e.prevX = 62.76;
  e.y = e.prevY = 31.63;
  world.tick = 30;
  predictor.onView(buildPlayerView(ctx, world, 0));
  predictor.update(30, 16.6, () => null);
  assert.ok(Math.hypot(predictor.visualX - 62.76, predictor.visualY - 31.63) < 1e-6);

  // Server teleports Operative back to base pad and sends two views before the client's next slow frame calls update().
  e.x = e.prevX = startX;
  e.y = e.prevY = startY;
  world.tick = 33;
  predictor.onView(buildPlayerView(ctx, world, 0));
  world.tick = 36;
  predictor.onView(buildPlayerView(ctx, world, 0));
  assert.ok(
    Math.hypot(predictor.visualX - startX, predictor.visualY - startY) < 1e-6,
    `must stay at base (${predictor.visualX}, ${predictor.visualY}) without overshooting`,
  );
  predictor.update(36, 100.0, () => null);
  world.tick = 39;
  predictor.onView(buildPlayerView(ctx, world, 0));
  assert.ok(Math.hypot(predictor.visualX - startX, predictor.visualY - startY) < 1e-6);
});
