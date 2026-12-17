// The fault seen in play: attacks were broken off when the target walked out of range although the start
// animation had already begun, because the figure follows the target by itself. A scripted match on the real rules
// core over a connection with 150 ms delay and up to 150 ms jitter: the enemy walks away every time an attack
// has started. Every started attack is released and hits; the client shows no attack it has to take back.
import assert from "node:assert/strict";
import { test } from "node:test";
import type { PlayerView } from "@cyberlane/protocol";
import { inAttackRange, submitCommand } from "@cyberlane/sim";
import { Nav } from "../src/game/nav.ts";
import { OrderGate } from "../src/game/orderGate.ts";
import { Predictor } from "../src/game/predict.ts";
import { Timeline } from "../src/game/timeline.ts";
import { AttackFlights } from "../src/game/vfxAttackFlight.ts";
import { FRAME, LagLink } from "./lagLink.ts";

test("started attack under lag: the enemy walks away during every wind-up and every started attack still hits", () => {
  // Without the standing guard: nobody attacks before the opening, and the enemy only walks its script.
  const link = new LagLink(150, false);
  const { ctx, world, me, foe } = link;
  link.put(me, -3);
  link.put(foe, 3.2);
  const predictor = new Predictor(new Nav(ctx.map, ctx.balance, "A"));
  const gate = new OrderGate();
  const timeline = new Timeline(30, ctx.windowTicks);
  const flights = new AttackFlights(ctx.balance.operative.attack.projectileSpeed, ctx.windowTicks, 30);
  let latest: PlayerView | null = null;
  const lookup = (id: number): { x: number; y: number; radius: number } | null => latest?.entities.find((e) => e.id === id) ?? null;

  // The enemy's script: a step of 1.2 m away along the lane whenever the core has started an attack at it.
  let along = 3.2;
  let started = 0;
  let released = 0;
  let releasedOutOfRange = 0;
  let swing = 0;
  let ready = me.atkReadyTick;
  const hp = foe.hp;
  const ticked = (): void => {
    if (me.atkReadyTick > ready) {
      released++;
      if (!inAttackRange(me, foe)) releasedOutOfRange++;
    }
    ready = me.atkReadyTick;
    if (me.swingTarget !== 0 && swing === 0) {
      started++;
      if (along < 14) {
        along += 1.2;
        const p = link.at(along);
        submitCommand(ctx, world, 1, { type: "move", x: p.x, y: p.y });
      }
    }
    swing = me.swingTarget;
  };
  let opened = false;
  for (let ms = 0; ms <= 9000; ms += FRAME) {
    for (const m of link.advance(ms, ticked)) {
      if (m.ack) {
        predictor.ack(m.ack.n, m.ack.applies, m.ack.seq);
        gate.ack(m.ack.n, m.ack.applies);
      }
      if (!m.view) continue;
      latest = m.view;
      timeline.push(m.view, m.at);
      predictor.onView(m.view);
      flights.onView(m.view);
      // As Game.onView: the attack event confirms the shown attack, the damage event times its hit.
      for (const ev of m.view.events) {
        if (ev.type === "attack" && ev.attacker === m.view.self.id) flights.confirm(ev.target, ev.tick);
        if (ev.type === "damage" && ev.attacker === m.view.self.id && ev.sourceKind === "basicAttack" && ev.target !== null) flights.scheduleHit(ev.target, ev.tick);
      }
    }
    const est = timeline.now(ms);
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
    flights.update(ms, est, { x: predictor.x, y: predictor.y, mode: predictor.mode, target: predictor.target, range: predictor.range }, lookup, latest?.self.alive ?? false);
  }
  // The opening attack starts and leaves in one tick, so it is not counted as started.
  assert.ok(started >= 6, `attacks started after the opening (${started})`);
  assert.ok(releasedOutOfRange >= 6, `the enemy had walked out of range when attacks were released (${releasedOutOfRange})`);
  assert.equal(released, started + 1, "every started attack was released");
  assert.ok(foe.hp < hp - released * 20, "and hit");
  // The opening attack is shown at the click and confirmed a round trip later (up to 600 ms on this link), after
  // a shown attack stops waiting in this mode's 100 ms windows: that take-back is the link's, not the rule's.
  assert.ok(flights.stats.takenBack <= 1, `the client took back no attack after the opening (${flights.stats.takenBack})`);
  assert.equal(flights.stats.fired, released, "the client showed every released attack");
});
