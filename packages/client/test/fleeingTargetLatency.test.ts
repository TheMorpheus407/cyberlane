// Attacks that are cast should also arrive. In the match that showed the fault
// the core lost no shot on its way; what was seen were attacks the client showed and the core never released. The
// client started its foreseen attack by the target's drawn place, which lies a moment in the past: a target that
// flees is drawn nearer than it is, so at the edge of the range the client showed shot after shot that faded in
// flight. A scripted chase on the real rules core, the client fed as the game feeds it (the target's drawn place,
// its place in the newest view and how far it can have walked since): no shown attack is taken back.
import assert from "node:assert/strict";
import { test } from "node:test";
import type { PlayerView } from "@cyberlane/protocol";
import { submitCommand } from "@cyberlane/sim";
import { Nav } from "../src/game/nav.ts";
import { OrderGate } from "../src/game/orderGate.ts";
import { Predictor } from "../src/game/predict.ts";
import { Timeline } from "../src/game/timeline.ts";
import { AttackFlights } from "../src/game/vfxAttackFlight.ts";
import { FRAME, LagLink } from "./lagLink.ts";

interface Chase {
  released: number;
  shown: number;
  confirmed: number;
  takenBack: number;
  damage: number;
}

/**
 * The own Operative attacks an enemy 5 m away who, from 1.5 s on, walks away along the lane at `foeSpeed` m/s
 * for ten seconds. `known` hands the client the core's place of the target as the game does; without it the
 * client has the drawn place only, as before.
 */
function chase(lagMs: number, foeSpeed: number, known: boolean): Chase {
  // Without the standing guard: the enemy only walks its script and does not turn to fight.
  const link = new LagLink(lagMs, false);
  const { ctx, world, me, foe } = link;
  link.put(me, -3);
  link.put(foe, 2);
  const predictor = new Predictor(new Nav(ctx.map, ctx.balance, "A"));
  const gate = new OrderGate();
  const timeline = new Timeline(30, ctx.windowTicks);
  const flights = new AttackFlights(ctx.balance.operative.attack.projectileSpeed, ctx.windowTicks, 30);
  let latest: PlayerView | null = null;
  const history: PlayerView[] = [];
  let est = 0;
  const lookup = (id: number): { x: number; y: number; radius: number } | null => latest?.entities.find((e) => e.id === id) ?? null;
  // As Game.frame: the target where it is drawn (the view of the render tick) and what the newest view knows.
  const drawn = (id: number): { x: number; y: number; radius: number; serverX?: number; serverY?: number; drift?: number } | null => {
    let old: PlayerView | undefined = history[0];
    for (const v of history) if (v.tick <= est - timeline.delay) old = v;
    const e = old?.entities.find((x) => x.id === id);
    const now = latest?.entities.find((x) => x.id === id);
    if (!e || !now || !latest) return null;
    if (!known) return { x: e.x, y: e.y, radius: e.radius };
    return { x: e.x, y: e.y, radius: e.radius, serverX: now.x, serverY: now.y, drift: (now.moveSpeed / 30) * Math.max(0, est - latest.tick) };
  };
  let released = 0;
  let ready = me.atkReadyTick;
  let fled = false;
  const hp = foe.hp;
  const ticked = (): void => {
    if (me.atkReadyTick > ready) released++;
    ready = me.atkReadyTick;
    foe.speed = foeSpeed / 30;
    foe.baseSpeed = foeSpeed / 30;
    if (!fled && world.tick > 45) {
      fled = true;
      const p = link.at(35);
      submitCommand(ctx, world, 1, { type: "move", x: p.x, y: p.y });
    }
  };
  let opened = false;
  for (let ms = 0; ms <= 12000; ms += FRAME) {
    for (const m of link.advance(ms, ticked)) {
      if (m.ack) {
        predictor.ack(m.ack.n, m.ack.applies, m.ack.seq);
        gate.ack(m.ack.n, m.ack.applies);
      }
      if (!m.view) continue;
      latest = m.view;
      history.push(m.view);
      if (history.length > 40) history.shift();
      timeline.push(m.view, m.at);
      predictor.onView(m.view);
      flights.onView(m.view);
      for (const ev of m.view.events) {
        if (ev.type === "attack" && ev.attacker === m.view.self.id) flights.confirm(ev.target, ev.tick);
        if (ev.type === "damage" && ev.attacker === m.view.self.id && ev.sourceKind === "basicAttack" && ev.target !== null) flights.scheduleHit(ev.target, ev.tick);
      }
    }
    est = timeline.now(ms);
    const enemy = latest?.entities.find((e) => e.kind === "operative" && e.team !== latest?.team);
    if (!opened && ms >= 1000 && enemy) {
      opened = true;
      const n = link.send(ms, { type: "attack", target: enemy.id });
      predictor.issueAttack(n, enemy.id, est);
      flights.setOrder(n);
      gate.ordered(n, est);
    }
    predictor.swing = flights.swing;
    predictor.update(est, FRAME, lookup);
    const own = { x: predictor.visualX, y: predictor.visualY, mode: predictor.mode, target: predictor.target, range: predictor.range, coreX: predictor.x, coreY: predictor.y };
    flights.update(ms, est, own, drawn, latest?.self.alive ?? false);
  }
  return { released, shown: flights.stats.fired, confirmed: flights.stats.confirmed, takenBack: flights.stats.takenBack, damage: hp - foe.hp };
}

test("fleeing target: by its drawn place alone the client shows attacks the core never releases", () => {
  // The fault of that match, on a local connection (5 ms each way): the enemy flees as fast as the own
  // Operative follows, and of the attacks the client shows a third and more fade in flight.
  const r = chase(5, 5, false);
  assert.ok(r.shown > r.released, `the client showed more attacks (${r.shown}) than the core released (${r.released})`);
  assert.ok(r.takenBack >= 3, `and took them back (${r.takenBack})`);
});

for (const foeSpeed of [4, 5, 5.5]) {
  test(`fleeing target at ${foeSpeed} m/s: every attack the client shows is released and hits`, () => {
    const r = chase(5, foeSpeed, true);
    assert.ok(r.released >= 5, `the core released attacks during the chase (${r.released})`);
    assert.equal(r.takenBack, 0, "the client took back no attack");
    assert.equal(r.confirmed, r.shown, "every shown attack was confirmed by the core");
    assert.ok(r.shown <= r.released, "an attack the client did not foresee is shown when the core's arrives");
    assert.ok(r.shown >= r.released - 2, `nearly every attack is still shown ahead (${r.shown} of ${r.released})`);
    assert.ok(r.damage > r.released * 20, "and the attacks hit");
  });
}

test("fleeing target: a target that stands is attacked as before, every attack shown ahead", () => {
  for (const lagMs of [5, 40]) {
    const r = chase(lagMs, 0.001, true);
    assert.equal(r.takenBack, 0);
    assert.equal(r.shown, r.released, `every attack was shown ahead at ${lagMs} ms`);
    assert.ok(r.released >= 10);
  }
});
