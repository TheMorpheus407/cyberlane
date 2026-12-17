// The prediction of the own casts (src/game/castPredict.ts) against the real rules core, with simulated time and
// latency as in prediction.test.ts: a 60 Hz client, a 30 Hz server with its command windows, 25 ms one way. The
// prediction draws in the present what the core creates one lead later; it is taken back when the core refuses
// the cast, when no confirmation comes, or when the wind-up is interrupted. Also the action gate (actionGate.ts),
// which keeps a quick action from replacing a cast in the same window.
import assert from "node:assert/strict";
import { test } from "node:test";
import { BUILDS, UPLINK } from "@cyberlane/botclient";
import { loadContent } from "@cyberlane/league";
import type { PlayerView, ViewEvent } from "@cyberlane/protocol";
import { wireView } from "@cyberlane/protocol";
import type { Entity, ProgramDef } from "@cyberlane/sim";
import { buildPlayerView, commitBuild, createContext, createWorld, getEntity, step, submitCommand } from "@cyberlane/sim";
import { ActionGate } from "../src/game/actionGate.ts";
import type { CastAimInfo, DrawnUnit } from "../src/game/castPredict.ts";
import { CastPredictor, CONFIRM_SLACK_TICKS, planCast } from "../src/game/castPredict.ts";
import type { HoloShape, HoloStyle } from "../src/game/holograms.ts";
import { Nav } from "../src/game/nav.ts";
import { Predictor } from "../src/game/predict.ts";
import { Timeline } from "../src/game/timeline.ts";
import type { ProgramInfo } from "../src/programs/model.ts";
import { ProgramBook } from "../src/programs/model.ts";

function botProgram(id: string): ProgramDef {
  for (const b of Object.values(BUILDS)) for (const s of b.opening) if ("program" in s && s.program.id === id) return s.program;
  throw new Error(`no ${id}`);
}

interface Drawn {
  ms: number;
  est: number;
  shapes: { shape: HoloShape; style: HoloStyle }[];
}

interface Harness {
  pred: CastPredictor;
  timeline: Timeline;
  info: ProgramInfo;
  windowTicks: number;
  self(): Entity;
  /** Positions of the server's own Program objects by tick (shots and zones). */
  serverShots: Map<number, { x: number; y: number }>;
  serverZones: Map<number, { kind: string; x: number; y: number }[]>;
  frames: Drawn[];
  /** Releases the Program at `ms` towards (ax, ay); `deliver` false drops the command on the way. */
  release(ms: number, ax: number, ay: number, deliver?: boolean): void;
  run(untilMs: number): void;
  /** Command number of the last release and the tick the server applies it (from the acknowledgement). */
  n: number;
  applies: number | null;
  /** Handles (the client's aliases) of the own shots and zones the views carried. */
  handles: Set<number>;
  events: ViewEvent[];
}

function setup(def: ProgramDef, o: { latencyMs?: number; mode?: string; map?: string; charges?: boolean } = {}): Harness {
  const latency = o.latencyMs ?? 25;
  const content = loadContent(o.map ?? "backstreet", o.mode ?? "1v1");
  const ctx = createContext(content.map, content.balance, content.mode, content.pricing);
  const world = createWorld(ctx, 1);
  world.players[0].credits = 1000000;
  const q = commitBuild(ctx, world, 0, { augments: {}, programs: [def] });
  assert.ok(q.ok, `build refused: ${q.reason}`);
  if (o.charges !== false) for (const ps of world.players[0].programs) ps.charges = ps.prog.maxCharges;
  const nav = new Nav(ctx.map, ctx.balance, "A");
  const book = new ProgramBook(content.balance);
  const info = book.info(world.players[0].build.programs[0]) as ProgramInfo;
  const timeline = new Timeline(30, ctx.windowTicks);
  const pred = new CastPredictor({ tickRate: 30, windowTicks: ctx.windowTicks, lineClear: (a, b, c, d) => nav.lineOfSight(a, b, c, d), width: ctx.map.width, height: ctx.map.height });
  const inbox: { at: number; view?: PlayerView; ack?: { n: number; applies: number; w: number; seq: number } }[] = [];
  const toServer: { at: number; n: number; x: number; y: number }[] = [];
  const nOfSeq = new Map<number, number>();
  let serverMs = 0;
  let pending: { ms: number; ax: number; ay: number; deliver: boolean } | null = null;
  let nextN = 1;
  const self = (): Entity => getEntity(world, world.players[0].entityId) as Entity;
  const h: Harness = {
    pred,
    timeline,
    info,
    windowTicks: ctx.windowTicks,
    self,
    serverShots: new Map(),
    serverZones: new Map(),
    frames: [],
    n: -1,
    applies: null,
    handles: new Set(),
    events: [],
    release(ms, ax, ay, deliver = true) {
      pending = { ms, ax, ay, deliver };
    },
    run(untilMs) {
      for (let ms = serverMs; ms <= untilMs; ms += 1000 / 60) {
        while (world.tick < Math.floor((ms * 30) / 1000)) {
          for (let i = toServer.length - 1; i >= 0; i--) {
            const c = toServer[i];
            if (c.at > (world.tick * 1000) / 30) continue;
            toServer.splice(i, 1);
            const env = submitCommand(ctx, world, 0, { type: "cast", program: info.id, x: c.x, y: c.y });
            if (env) inbox.push({ at: (world.tick * 1000) / 30 + latency, ack: { n: c.n, applies: (env.window + 1) * ctx.windowTicks, w: env.window, seq: env.seq } });
          }
          step(ctx, world);
          for (const e of world.entities) {
            if (e.removed || e.srcId !== self().id) continue;
            if (e.kind === "projectile" && e.subtype === "program") h.serverShots.set(world.tick, { x: e.x, y: e.y });
            if (e.kind === "zone") {
              const list = h.serverZones.get(world.tick) ?? [];
              list.push({ kind: e.subtype, x: e.x, y: e.y });
              h.serverZones.set(world.tick, list);
            }
          }
          if (world.tick % ctx.windowTicks === 0) {
            const { snapshot, events } = wireView(buildPlayerView(ctx, world, 0));
            inbox.push({ at: (world.tick * 1000) / 30 + latency, view: { ...snapshot, events } });
          }
        }
        inbox.sort((a, b) => a.at - b.at);
        while (inbox.length > 0 && inbox[0].at <= ms) {
          const m = inbox.shift() as (typeof inbox)[number];
          const est = timeline.now(ms);
          if (m.ack) {
            pred.ack(m.ack.n, m.ack.applies, m.ack.w);
            nOfSeq.set(m.ack.seq, m.ack.n);
            if (m.ack.n === h.n) h.applies = m.ack.applies;
          }
          if (m.view) {
            timeline.push(m.view, m.at);
            pred.onView(m.view, timeline.now(ms), ms);
            for (const e of m.view.entities) if (e.kind === "projectile" && e.sourceId === m.view.self.id) h.handles.add(e.id);
            for (const z of m.view.zones) if (z.sourceId === m.view.self.id) h.handles.add(z.id);
            for (const ev of m.view.events) {
              h.events.push(ev);
              if (ev.type === "cast" && ev.caster === m.view.self.id) pred.confirm(ev);
              if (ev.type === "rejected" && ev.command === "cast") {
                const n = nOfSeq.get(ev.seq);
                if (n !== undefined) pred.takeBack(n, ms);
              }
              if (ev.type === "castEnded") pred.castEnded(ev.program, est, ms);
            }
          }
        }
        const est = timeline.now(ms);
        if (pending && ms >= pending.ms) {
          const p = pending;
          pending = null;
          const n = nextN++;
          h.n = n;
          h.applies = null;
          const s = self();
          const aim: CastAimInfo = { sx: s.x, sy: s.y, ax: p.ax, ay: p.ay, target: null, team: "A" };
          pred.begin(n, info, 0, aim, est);
          if (p.deliver) toServer.push({ at: ms + latency, n, x: p.ax, y: p.ay });
        }
        const s = self();
        const frame: Drawn = { ms, est, shapes: [] };
        pred.draw(est, ms, { x: s.x, y: s.y, r: s.radius }, [] as DrawnUnit[], () => null, 0xffffff, (shape, style) => frame.shapes.push({ shape, style }));
        h.frames.push(frame);
        serverMs = ms + 1000 / 60;
      }
    },
  };
  return h;
}

/** Server position of the shot at a fractional tick, between the ticks around it. */
function serverAt(h: Harness, t: number): { x: number; y: number } | null {
  const a = h.serverShots.get(Math.floor(t));
  const b = h.serverShots.get(Math.floor(t) + 1);
  if (!a || !b) return null;
  const f = t - Math.floor(t);
  return { x: a.x + (b.x - a.x) * f, y: a.y + (b.y - a.y) * f };
}

test("cast prediction: a skillshot's wind-up shows in the frame of the release and its shot flies where the server's will, one lead earlier", () => {
  const h = setup(botProgram("needle"));
  h.run(1000);
  const s = h.self();
  h.release(1003, s.x + 10, s.y);
  h.run(2600);
  const release = h.frames.find((f) => f.ms >= 1003) as Drawn;
  assert.ok(release.shapes.some((x) => x.shape.kind === "line" && x.style.progress !== undefined), "the wind-up line is drawn in the first frame after the release");
  assert.ok(h.applies !== null, "acknowledged");
  const lead = (h.applies as number) - release.est;
  assert.ok(lead > 0 && lead <= h.windowTicks + 2, `the prediction leads by the wait for the window (${lead.toFixed(2)} ticks)`);
  // The shot leaves when the wind-up ends: 0.1 s = 3 ticks after the release, in the prediction's time, plus the
  // tick in which the core creates it (it moves from the next tick on).
  const firstBolt = h.frames.find((f) => f.shapes.some((x) => x.shape.kind === "bolt")) as Drawn;
  assert.ok(firstBolt.est - release.est >= 4 - 0.01 && firstBolt.est - release.est < 4 + 0.6, `the shot leaves after the wind-up (${(firstBolt.est - release.est).toFixed(2)} ticks)`);
  // Each drawn bolt against the server's shot one lead later.
  let compared = 0;
  let largest = 0;
  for (const f of h.frames) {
    const bolt = f.shapes.find((x) => x.shape.kind === "bolt");
    if (!bolt || bolt.shape.kind !== "bolt" || (bolt.style.opacity ?? 1) < 0.99) continue;
    const srv = serverAt(h, f.est + lead);
    if (!srv) continue;
    largest = Math.max(largest, Math.hypot(bolt.shape.x - srv.x, bolt.shape.y - srv.y));
    compared++;
  }
  assert.ok(compared >= 10, `${compared} frames compared`);
  assert.ok(largest < 0.1, `the predicted shot stays within ${largest.toFixed(2)} m of the server's (one lead later)`);
  assert.equal(h.pred.stats.confirmed, 1);
  assert.equal(h.pred.stats.takenBack, 0);
  assert.ok(h.pred.stats.corrected >= 1, "moved onto the server's shot once it was in a view");
  assert.ok([...h.handles].some((id) => h.pred.covers(id)), "the server's own shot is not drawn a second time");
  // Nothing of it is left once the shot has flown its range.
  assert.equal(h.frames[h.frames.length - 1].shapes.length, 0);
});

test("cast prediction: a delayed ground circle shows its telegraph at once, at the point and with the landing time of the server's", () => {
  const h = setup(botProgram("mire"));
  h.run(1000);
  const s = h.self();
  // Aimed 20 m away: the core pulls the centre in to the 11 m cast range, and so does the prediction.
  h.release(1010, s.x + 20, s.y);
  h.run(5500);
  const release = h.frames.find((f) => f.ms >= 1010) as Drawn;
  const lead = (h.applies as number) - release.est;
  const tele = release.shapes.find((x) => x.shape.kind === "circle" && x.style.progress !== undefined);
  assert.ok(tele && tele.shape.kind === "circle", "the telegraph is drawn in the frame of the release (no wind-up)");
  let serverTele: { x: number; y: number } | null = null;
  let serverLanded = -1;
  let serverZone: { x: number; y: number } | null = null;
  for (const [tick, zones] of [...h.serverZones.entries()].sort((a, b) => a[0] - b[0])) {
    const t = zones.find((z) => z.kind === "telegraph");
    if (t) {
      serverTele ??= t;
      serverLanded = tick + 1;
    }
    serverZone ??= zones.find((z) => z.kind === "zone") ?? null;
  }
  assert.ok(serverTele && serverZone, "the server had a telegraph and then a zone");
  assert.ok(Math.hypot(tele.shape.x - serverTele.x, tele.shape.y - serverTele.y) < 0.05, "same centre as the server's (pulled in to the range)");
  const lastTele = [...h.frames].reverse().find((f) => f.shapes.some((x) => x.shape.kind === "circle" && x.style.progress !== undefined)) as Drawn;
  assert.ok(Math.abs(lastTele.est + lead - serverLanded) < 1.6, `lands with the server's, one lead earlier (${(lastTele.est + lead - serverLanded).toFixed(2)} ticks)`);
  const zoneFrame = h.frames.find((f) => f.est > lastTele.est && f.shapes.some((x) => x.shape.kind === "circle" && x.style.progress === undefined));
  assert.ok(zoneFrame, "then the zone the circle leaves behind");
  const zone = zoneFrame.shapes.find((x) => x.shape.kind === "circle" && x.style.progress === undefined);
  assert.ok(zone && zone.shape.kind === "circle" && Math.hypot(zone.shape.x - serverZone.x, zone.shape.y - serverZone.y) < 0.05);
  assert.ok(h.pred.stats.corrected >= 2, "telegraph and zone of the server were both claimed by the prediction");
  assert.ok([...h.handles].some((id) => h.pred.covers(id)), "and are not drawn a second time");
});

test("cast prediction: a cast the core refuses is taken back (refused style, then gone)", () => {
  const h = setup(botProgram("needle"), { charges: false });
  h.run(1000);
  const s = h.self();
  h.release(1003, s.x + 10, s.y);
  h.run(1700);
  assert.ok(h.events.some((e) => e.type === "rejected" && e.reason === "noCharge"), "the core refused it (no charge)");
  assert.equal(h.pred.stats.takenBack, 1);
  assert.equal(h.pred.stats.confirmed, 0);
  const refusedAt = h.frames.find((f) => f.shapes.some((x) => x.style.invalid === true));
  assert.ok(refusedAt, "drawn in the refused style once taken back");
  const later = h.frames.filter((f) => f.ms > refusedAt.ms + 260);
  assert.ok(later.length > 0 && later.every((f) => f.shapes.length === 0), "and gone after the fade");
  assert.ok(!h.frames.some((f) => f.shapes.some((x) => x.shape.kind === "bolt" && x.style.invalid !== true && f.ms > refusedAt.ms)), "no shot flies on after it");
});

test("cast prediction: without the server's confirmation the prediction is taken back after two windows and 9 ticks", () => {
  const h = setup(botProgram("needle"));
  h.run(1000);
  const s = h.self();
  h.release(1003, s.x + 10, s.y, false);
  h.run(2200);
  assert.equal(h.pred.stats.takenBack, 1);
  const release = h.frames.find((f) => f.ms >= 1003) as Drawn;
  const firstRefused = h.frames.find((f) => f.shapes.some((x) => x.style.invalid === true)) as Drawn;
  const waited = firstRefused.est - release.est;
  const limit = 2 * h.windowTicks + CONFIRM_SLACK_TICKS;
  // Views come once per window: the timeout is noticed at the first view after the limit.
  assert.ok(waited > limit && waited <= limit + h.windowTicks + 1, `taken back after ${waited.toFixed(1)} ticks (limit ${limit})`);
});

test("cast prediction: an interrupted wind-up takes back what was not created yet; an own order ends a channel", () => {
  const content = loadContent("backstreet", "1v1");
  const book = new ProgramBook(content.balance);
  const nav = new Nav(content.map, content.balance, "A");
  const pred = new CastPredictor({ tickRate: 30, windowTicks: 3, lineClear: (a, b, c, d) => nav.lineOfSight(a, b, c, d), width: content.map.width, height: content.map.height });
  const lance = book.info(botProgram("lance")) as ProgramInfo;
  const aim: CastAimInfo = { sx: 20, sy: 41, ax: 30, ay: 41, target: null, team: "A" };
  pred.begin(1, lance, 0, aim, 100);
  assert.equal(pred.busyUntil(), 106, "0.2 s of wind-up hold the Operative");
  assert.equal(pred.serverBusyUntil(), 109, "on the server the wind-up starts a window later (until acknowledged)");
  pred.ack(1, 105, 34);
  assert.equal(pred.serverBusyUntil(), 111, "a further cast must reach the core after the server's wind-up");
  pred.castEnded("lance", 102, 0);
  assert.equal(pred.stats.takenBack, 1, "nothing was out yet: the whole cast is taken back");
  // A channel (the Uplink): four seconds of standing still, ended by an own move.
  const uplink = book.info(UPLINK) as ProgramInfo;
  pred.begin(2, uplink, 0, aim, 200);
  assert.equal(pred.busyUntil(), 320);
  pred.ownerActed(230);
  assert.equal(pred.busyUntil(), 230, "the channel ends where the owner acted");
});

test("cast prediction: a shot that stops at the first unit waits where it meets one and flies on once the server's shot passed it", () => {
  const content = loadContent("backstreet", "1v1");
  const book = new ProgramBook(content.balance);
  const nav = new Nav(content.map, content.balance, "A");
  const pred = new CastPredictor({ tickRate: 30, windowTicks: 3, lineClear: () => true, width: content.map.width, height: content.map.height });
  const needle = book.info(botProgram("needle")) as ProgramInfo;
  void nav;
  const aim: CastAimInfo = { sx: 20, sy: 41, ax: 30, ay: 41, target: null, team: "A" };
  const c = pred.begin(7, needle, 0, aim, 100);
  pred.ack(7, 103, 33);
  const units: DrawnUnit[] = [{ id: 50, x: 26, y: 41.3, radius: 0.4, team: "B", kind: "drone" }];
  const self = { x: 20, y: 41, r: 0.5 };
  const bolts: { x: number; opacity: number }[] = [];
  const draw = (est: number, ms: number): void => {
    pred.draw(est, ms, self, units, () => null, 0xffffff, (shape, style) => {
      if (shape.kind === "bolt") bolts.push({ x: shape.x, opacity: style.opacity ?? 1 });
    });
  };
  for (let k = 0; k <= 20; k++) draw(103 + k * 0.5, 1000 + k * 16.7);
  const held = c.pieces[0];
  assert.ok(held.kind === "shot" && held.held !== null, "it waits at the Drone");
  // Entry into the Drone: centre 6 m along, 0.3 m across, reach 0.6 + 0.4 m.
  assert.ok(held.kind === "shot" && Math.abs((held.held as number) - (6 - Math.sqrt(1 - 0.09))) < 1e-6);
  assert.ok(Math.max(...bolts.map((b) => b.x)) <= 20 + (held.held as number) + 1e-6, "never drawn past the Drone");
  // The server's shot shows up beyond the Drone: the prediction flies on.
  const view = (tick: number, rangeLeft: number, x: number): PlayerView =>
    ({ tick, self: { id: 1, alive: true }, zones: [], entities: [{ id: 900, kind: "projectile", subtype: "program", team: "A", x, y: 41, vx: 26, vy: 0, rangeLeft, sourceId: 1, program: "needle", radius: 0.6 }] }) as unknown as PlayerView;
  pred.onView(view(111, 13 - 4, 24), 114, 1200);
  pred.onView(view(114, 13 - 7.5, 27.5), 117, 1300);
  assert.ok(held.kind === "shot" && held.held === null && held.passed.includes(50), "flies on past the Drone it missed");
  assert.equal(pred.stats.resumed, 1);
  bolts.length = 0;
  draw(118, 1316);
  assert.ok(bolts.length === 1 && bolts[0].x > 26 && bolts[0].opacity > 0.9, "drawn again beyond the Drone");
});

test("cast prediction: the plan of a cast follows the core's geometry (walls, pulled-in circles, delays)", () => {
  const content = loadContent("district", "4v4");
  const book = new ProgramBook(content.balance);
  const nav = new Nav(content.map, content.balance, "A");
  const opts = { tickRate: 30, windowTicks: 3, lineClear: (a: number, b: number, c: number, d: number) => nav.lineOfSight(a, b, c, d), width: content.map.width, height: content.map.height };
  const needle = book.info(botProgram("needle")) as ProgramInfo;
  // Find a spot where a wall stands within the Needle's 13 m to the east.
  let blocked: { x: number; y: number; wall: number } | null = null;
  for (let y = 5; y < content.map.height - 5 && !blocked; y += 1.5) {
    for (let x = 5; x < content.map.width - 20 && !blocked; x += 1.5) {
      if (!nav.isOpen(x, y)) continue;
      const plan = planCast(needle, 0, { sx: x, sy: y, ax: x + 10, ay: y, target: null, team: "A" }, opts);
      const p = plan[0].piece;
      if (p.kind === "shot" && p.wall > 2 && p.wall < 10) blocked = { x, y, wall: p.wall };
    }
  }
  assert.ok(blocked, "a wall within reach somewhere on District");
  assert.ok(!nav.lineOfSight(blocked.x + blocked.wall, blocked.y, blocked.x + blocked.wall + 26 / 30 + 0.01, blocked.y), "the shot ends where the core's step-wise wall test stops it");
  const mire = book.info(botProgram("mire")) as ProgramInfo;
  const plan = planCast(mire, 0, { sx: 50, sy: 50, ax: 50, ay: 80, target: null, team: "A" }, opts);
  assert.deepEqual(
    plan.map((p) => ({ delay: p.delay, kind: p.piece.kind, mode: p.piece.kind === "zone" ? p.piece.mode : null })),
    [
      { delay: 0, kind: "zone", mode: "telegraph" },
      { delay: 12, kind: "zone", mode: "zone" },
    ],
    "telegraph now, the zone when it lands (0.4 s)",
  );
  const t = plan[0].piece;
  assert.ok(t.kind === "zone" && t.x === 50 && Math.abs(t.y - 61) < 1e-9, "centre pulled in to the 11 m range");
  const pulse = book.info(botProgram("pulse")) as ProgramInfo;
  const nova = planCast(pulse, 0, { sx: 50, sy: 50, ax: 60, ay: 50, target: null, team: "A" }, opts);
  assert.equal(nova.length, 1);
  assert.equal(nova[0].piece.kind, "area", "an instant area flashes; its hits are the server's");
  // Effects on units (the targeted Lock) are not predicted at all.
  const lock = book.info(botProgram("lock")) as ProgramInfo;
  assert.equal(planCast(lock, 0, { sx: 50, sy: 50, ax: 55, ay: 50, target: { id: 3, x: 55, y: 50, radius: 0.5 }, team: "A" }, opts).length, 0);
});

test("prediction: the own Operative stands during its wind-up and walks on afterwards", () => {
  const content = loadContent("backstreet", "1v1");
  const nav = new Nav(content.map, content.balance, "A");
  const p = new Predictor(nav);
  p.onView({ tick: 0, self: { alive: true, x: 20, y: 41, moveSpeed: 5, attackRange: 6, radius: 0.5 } } as unknown as PlayerView);
  p.issueMove(1, 30, 41, 0);
  p.update(0, 16, () => null);
  p.holdUntil = 6;
  for (let t = 1; t <= 6; t++) p.update(t, 33, () => null);
  assert.ok(Math.hypot(p.x - 20, p.y - 41) < 1e-9, "no step during the six ticks of wind-up");
  p.update(9, 100, () => null);
  assert.ok(Math.abs(Math.hypot(p.x - 20, p.y - 41) - 3 * (5 / 30)) < 1e-6, "three ticks of walking after it (along the first leg of the route)");
});

test("action gate: an action waits while an own cast has not reached its window boundary; a replaced action is reported", () => {
  const g = new ActionGate(3);
  assert.equal(g.castOpen(10), false);
  g.note(1, "cast", 10);
  assert.equal(g.castOpen(10.5), true, "before the acknowledgement");
  assert.deepEqual(g.ack(1, 3), []);
  assert.equal(g.castOpen(11.9), true, "acknowledged for window 3: applied at tick 12");
  assert.equal(g.castOpen(12), false, "the boundary has passed");
  // An attack and a cast acknowledged for the same window: the core keeps the later one.
  g.note(2, "attack", 20);
  g.note(3, "cast", 20.2);
  assert.deepEqual(g.ack(2, 6), []);
  assert.deepEqual(g.ack(3, 6), [{ n: 2, kind: "attack" }]);
  // A refused cast holds nothing back; neither does one whose acknowledgement never comes.
  g.note(4, "cast", 30);
  g.forget(4);
  assert.equal(g.castOpen(30), false);
  g.note(5, "cast", 40);
  assert.equal(g.castOpen(69), true);
  assert.equal(g.castOpen(70), false);
});

test("cast prediction: render-tick impact pacing keeps a skillshot alive until the exact damage tick", () => {
  const content = loadContent("backstreet", "1v1");
  const book = new ProgramBook(content.balance);
  const pred = new CastPredictor({ tickRate: 30, windowTicks: 3, lineClear: () => true, width: content.map.width, height: content.map.height });
  const needle = book.info(botProgram("needle")) as ProgramInfo;
  const aim: CastAimInfo = { sx: 20, sy: 41, ax: 30, ay: 41, target: null, team: "A" };
  pred.begin(9, needle, 0, aim, 100);
  pred.ack(9, 103, 33);
  const self = { x: 20, y: 41, r: 0.5 };
  const target = { id: 77, x: 26.5, y: 41, r: 0.5 };
  const units: DrawnUnit[] = [{ id: 77, x: target.x, y: target.y, radius: target.r, team: "B", kind: "operative" }];
  const drawAt = (est: number, renderTick: number, ms: number) => {
    const bolts: { x: number; opacity: number }[] = [];
    pred.draw(est, ms, self, units, (id) => (id === 77 ? target : null), 0xff4f9a, (shape, style) => {
      if (shape.kind === "bolt") bolts.push({ x: shape.x, opacity: style.opacity ?? 1 });
    }, renderTick);
    return bolts;
  };
  // Advance in render-paced mode before server damage arrives (renderTick trails est by 5 ticks).
  for (let k = 0; k < 8; k++) {
    const est = 104 + k;
    const bolts = drawAt(est, est - 5, 1000 + k * 33.3);
    assert.equal(bolts.length, 1, `bolt stays visible before damage event at est=${est}`);
    assert.ok(bolts[0].opacity > 0.99, "no premature fade while approaching target");
  }
  // Server damage arrives for tick 114 while renderTick is 107; bolt glides to target and ends on renderTick=114.
  pred.scheduleHit("needle", 77, 114);
  let lastX = 0;
  for (let rt = 108; rt < 114; rt++) {
    const bolts = drawAt(rt + 5, rt, 1300 + (rt - 108) * 33.3);
    assert.equal(bolts.length, 1, `bolt stays visible until hitTick at renderTick=${rt}`);
    assert.ok(bolts[0].opacity > 0.99);
    lastX = bolts[0].x;
  }
  assert.ok(lastX > 25.0 && lastX <= 26.5, `bolt arrives at target front surface (${lastX.toFixed(2)})`);
  assert.equal(drawAt(119, 114, 1500).length, 0, "bolt terminates on the exact scheduled damage tick");
});
