import assert from "node:assert/strict";
import { test } from "node:test";
import type { Bot } from "@cyberlane/botclient";
import { createBot } from "@cyberlane/botclient";
import { loadContent } from "@cyberlane/league";
import type { PlayerView } from "@cyberlane/sim";
import { buildPlayerView, createContext, createWorld, step, submitCommand, teamName } from "@cyberlane/sim";
import type { Snapshot, ViewMessage } from "../src/index.ts";
import { decodeServerMessage, encodeMessage, roundDeep, roundNumber, ViewDecoder, ViewEncoder, wireView } from "../src/index.ts";

/** Plays a bot match window by window and hands every seat's view at every boundary to `visit`. */
function playWindows(mapId: string, modeId: string, seed: number, windows: number, visit: (seat: number, view: PlayerView) => void, botTypes?: string[]): void {
  const content = loadContent(mapId, modeId);
  const ctx = createContext(content.map, content.balance, content.mode);
  const world = createWorld(ctx, seed);
  const roster = content.mode.defaultBots ?? [];
  const bots: Bot[] = [];
  for (let seat = 0; seat < ctx.seats; seat++) {
    const spec = roster[seat % ctx.teamSize];
    bots.push(
      createBot(botTypes ? botTypes[seat % botTypes.length] : spec.type, {
        seat,
        team: teamName(world.players[seat].team),
        slot: world.players[seat].slot,
        teamSize: ctx.teamSize,
        seed,
        tickRate: ctx.rules.tickRate,
        windowTicks: ctx.windowTicks,
        map: content.map,
        balance: ctx.balance,
        mode: content.mode,
        lane: spec.lane,
      }),
    );
  }
  for (let w = 0; w < windows && world.winner === -1; w++) {
    for (let seat = 0; seat < ctx.seats; seat++) {
      const view = buildPlayerView(ctx, world, seat);
      visit(seat, view);
      for (const cmd of bots[seat].onWindow(view)) submitCommand(ctx, world, seat, cmd);
    }
    for (let i = 0; i < ctx.windowTicks; i++) step(ctx, world);
  }
}

test("roundNumber and roundDeep: 0.01 steps, integers unchanged, no negative zero, fresh copies", () => {
  assert.equal(roundNumber(1.23456), 1.23);
  assert.equal(roundNumber(-0.001), 0);
  assert.ok(Object.is(roundNumber(-0.001), 0));
  assert.ok(Object.is(roundNumber(-0), 0));
  assert.equal(roundNumber(41.666666), 41.67);
  assert.equal(roundNumber(123456789), 123456789);
  const src = { a: [1.005, { b: 2.4449 }], c: "x", d: null, e: true };
  const out = roundDeep(src);
  assert.deepEqual(out, { a: [1, { b: 2.44 }], c: "x", d: null, e: true });
  assert.notEqual(out.a, src.a);
});

test("wireView: canonical form, entities by handle, no shared references with the core's view", () => {
  playWindows("district", "4v4", 5, 400, (seat, view) => {
    if (seat !== 0 || view.window % 100 !== 99) return;
    const { snapshot, events } = wireView(view);
    for (let i = 1; i < snapshot.entities.length; i++) assert.ok(snapshot.entities[i - 1].id < snapshot.entities[i].id);
    assert.notEqual(snapshot.self, view.self);
    assert.notEqual(snapshot.players[0].build, view.players[0].build);
    assert.equal(snapshot.entities.length, view.entities.length);
    assert.equal(events.length, view.events.length);
    assert.deepEqual(snapshot.self.build, view.self.build, "the shop sees exact bought values");
    assert.deepEqual(snapshot.players.map(p => p.build), view.players.map(p => p.build), "the public builds remain exact");
    const { self, players, ...live } = snapshot;
    assert.deepEqual(roundDeep(live), live, "live values are already canonical");
    assert.equal(self.x, roundNumber(view.self.x));
    assert.equal(players.length, view.players.length);
    assert.ok(!("events" in snapshot));
  });
});

test("view messages: deltas rebuild exactly the snapshot the server meant, over a whole match start", () => {
  for (const [mapId, modeId, seats] of [
    ["backstreet", "1v1", [0, 1]],
    ["district", "4v4", [0, 5]],
  ] as const) {
    const encoders = new Map<number, ViewEncoder>();
    const decoders = new Map<number, ViewDecoder>();
    let keyBytes = 0;
    let deltaBytes = 0;
    let deltas = 0;
    playWindows(mapId, modeId, 11, 1800, (seat, view) => {
      if (!(seats as readonly number[]).includes(seat)) return;
      let enc = encoders.get(seat);
      let dec = decoders.get(seat);
      if (!enc || !dec) {
        enc = new ViewEncoder();
        dec = new ViewDecoder();
        encoders.set(seat, enc);
        decoders.set(seat, dec);
      }
      const { snapshot, events } = wireView(view);
      const msg = enc.message(snapshot, events);
      const text = encodeMessage(msg);
      const full = JSON.stringify({ t: "view", key: true, s: snapshot, e: events });
      keyBytes += full.length;
      if (!msg.key) {
        deltaBytes += text.length;
        deltas++;
      }
      const received = decodeServerMessage(text) as ViewMessage;
      const rebuilt = dec.apply(received);
      assert.ok(rebuilt, "a delta always has its base on an ordered connection");
      assert.deepEqual(rebuilt, { ...(JSON.parse(JSON.stringify(snapshot)) as Snapshot), events: JSON.parse(JSON.stringify(events)) });
    });
    assert.ok(deltas > 1000);
    assert.ok(deltaBytes / deltas < (keyBytes / (deltas + seats.length)) * 0.6, `${mapId}: deltas are much smaller than full snapshots`);
  }
});

test("view messages: a reset encoder sends a full snapshot, a decoder without base waits for one", () => {
  const enc = new ViewEncoder();
  const dec = new ViewDecoder();
  let n = 0;
  playWindows("backstreet", "1v1", 2, 40, (seat, view) => {
    if (seat !== 0) return;
    n++;
    if (n === 20) enc.reset();
    const { snapshot, events } = wireView(view);
    const msg = enc.message(snapshot, events);
    assert.equal(msg.key, n === 1 || n === 20);
    if (n < 10) return; // the decoder joins late: the first deltas it sees have no base
    const out = dec.apply(JSON.parse(encodeMessage(msg)) as ViewMessage);
    if (n < 20) assert.equal(out, null);
    else assert.equal(out?.tick, snapshot.tick);
  });
});

test("view messages: Programs, zones, casts and charge states survive the delta encoding exactly (Program bots)", () => {
  const enc = new ViewEncoder();
  const dec = new ViewDecoder();
  let zones = 0;
  let programShots = 0;
  let charged = 0;
  playWindows(
    "backstreet",
    "1v1",
    4,
    5000,
    (seat, view) => {
      if (seat !== 0) return;
      const { snapshot, events } = wireView(view);
      const msg = enc.message(snapshot, events);
      const rebuilt = dec.apply(JSON.parse(encodeMessage(msg)) as ViewMessage);
      assert.deepEqual(rebuilt, { ...(JSON.parse(JSON.stringify(snapshot)) as Snapshot), events: JSON.parse(JSON.stringify(events)) });
      if (snapshot.zones.length > 0) zones++;
      if (snapshot.entities.some((e) => e.subtype === "program")) programShots++;
      if (snapshot.self.programs.some((p) => p.charges > 0)) charged++;
    },
    ["zone", "poke"],
  );
  assert.ok(zones > 20, `saw zones in ${zones} views`);
  assert.ok(programShots > 20, `saw Program shots in ${programShots} views`);
  assert.ok(charged > 100, `saw charged Programs in ${charged} views`);
});

test("view messages: buffs, pickups, Sensors and the objectives survive the delta encoding exactly (M5)", () => {
  const enc = new ViewEncoder();
  const dec = new ViewDecoder();
  let buffs = 0;
  let pickups = 0;
  let sensors = 0;
  let held = 0;
  let objectives = 0;
  playWindows("district", "4v4", 7, 3200, (seat, view) => {
    if (seat !== 3) return;
    const { snapshot, events } = wireView(view);
    const msg = enc.message(snapshot, events);
    const rebuilt = dec.apply(JSON.parse(encodeMessage(msg)) as ViewMessage);
    assert.deepEqual(rebuilt, { ...(JSON.parse(JSON.stringify(snapshot)) as Snapshot), events: JSON.parse(JSON.stringify(events)) });
    if (snapshot.self.buffs.length > 0) buffs++;
    if (snapshot.entities.some((e) => e.kind === "pickup" && e.buffs.length === 1 && e.expiresIn > 0)) pickups++;
    if (snapshot.entities.some((e) => e.kind === "sensor")) sensors++;
    if (snapshot.objectives.some((o) => o.type === "relay" && o.owner !== null)) held++;
    if (events.some((e) => e.type === "objective")) objectives++;
    assert.equal(snapshot.objectives.length, 2);
  });
  assert.ok(buffs > 50, `the jungler held a buff in ${buffs} views`);
  assert.ok(pickups > 0, `saw a pickup in ${pickups} views`);
  assert.ok(sensors > 0, `saw Sensors in ${sensors} views`);
  assert.ok(held > 100, `the Relay was held in ${held} views`);
  assert.ok(objectives > 0, "an objective event arrived");
});

test("view messages: EntityView.attackCharge delta drops from 1 back to 0 cleanly (protocol v5)", () => {
  const enc = new ViewEncoder();
  const dec = new ViewDecoder();
  const content = loadContent("backstreet", "1v1");
  const ctx = createContext(content.map, content.balance, content.mode);
  const world = createWorld(ctx, 1);
  const baseView = buildPlayerView(ctx, world, 0);
  const { snapshot: s0, events: e0 } = wireView(baseView);
  const s1: Snapshot = {
    ...s0,
    tick: s0.tick + 3,
    window: s0.window + 1,
    entities: s0.entities.map((ent, idx) => (idx === 0 ? { ...ent, attackCharge: 1 } : ent)),
  };
  const s2: Snapshot = {
    ...s1,
    tick: s1.tick + 3,
    window: s1.window + 1,
    entities: s1.entities.map((ent, idx) => (idx === 0 ? { ...ent, attackCharge: 0 } : ent)),
  };
  const m0 = JSON.parse(encodeMessage(enc.message(s0, e0))) as ViewMessage;
  const m1 = JSON.parse(encodeMessage(enc.message(s1, []))) as ViewMessage;
  const m2 = JSON.parse(encodeMessage(enc.message(s2, [{ type: "attackArc", tick: s2.tick, attacker: s0.entities[0].id, targets: [s0.entities[0].id], program: "chargedarc" }]))) as ViewMessage;
  assert.equal(dec.apply(m0)?.entities[0].attackCharge, 0);
  assert.equal(dec.apply(m1)?.entities[0].attackCharge, 1);
  const r2 = dec.apply(m2);
  assert.equal(r2?.entities[0].attackCharge, 0, "delta must clear attackCharge back to 0");
  assert.equal(r2?.events[0].type, "attackArc");
});
