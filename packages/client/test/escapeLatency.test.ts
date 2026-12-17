// The fault seen in play: after an escape spell the figure turned round once more and tried to attack
// although the player had already run away (the machine lagged). Here the real rules core runs against the client's
// order handling (prediction, order gate, attack-move following) over a connection with 150 ms delay, up to
// 150 ms jitter on top and a client frame that stalls for 400 ms right after the escape.
import assert from "node:assert/strict";
import { test } from "node:test";
import type { PlayerView } from "@cyberlane/protocol";
import { ORDER_ATTACK, commitBuild } from "@cyberlane/sim";
import { Nav } from "../src/game/nav.ts";
import { followAttackMove, OrderGate } from "../src/game/orderGate.ts";
import { Predictor } from "../src/game/predict.ts";
import { Timeline } from "../src/game/timeline.ts";
import { FRAME, LagLink } from "./lagLink.ts";

const DASH = { id: "dash", root: { block: "act.active", charges: { block: "act.charges", max: 1, sources: [{ block: "rch.time", seconds: 10 }] }, do: [{ block: "mob.dash", distance: 8, speed: 30, toward: "aim" }] } };

interface Report {
  /** Largest distance the drawn figure came back towards the enemy after the escape was pressed. */
  turnedBack: number;
  attackModeAfterEscape: boolean;
  /** Views that arrived after the escape and still showed the old attack order: what the gate must hold back. */
  staleViews: number;
  serverAttacksAfterCast: number;
  serverOrderAttackAtEnd: boolean;
  endDistance: number;
}

/** `opening`: the order the player fights under; `walkOn`: a move click 120 ms after the escape. */
function play(opening: "attack" | "attackMove", walkOn: boolean): Report {
  const link = new LagLink();
  const { ctx, world, me, foe, mid, ux, uy } = link;
  world.players[0].credits = 1000000;
  assert.ok(commitBuild(ctx, world, 0, { augments: {}, programs: [DASH as never] }).ok);
  for (const ps of world.players[0].programs) ps.charges = ps.prog.maxCharges;
  // Both on the lane's middle, 5 m apart along the lane; the escape goes back along the lane.
  link.put(me, -3);
  link.put(foe, 2);
  // The enemy is a target here: it holds, as after `stop`, and does not follow. The player's figure stands guard as
  // shipped, so this also holds the guard to the escape: it does not bring the figure back.
  foe.hold = true;

  const predictor = new Predictor(new Nav(ctx.map, ctx.balance, "A"));
  const gate = new OrderGate();
  const timeline = new Timeline(30, ctx.windowTicks);
  let latest: PlayerView | null = null;
  const lookup = (id: number): { x: number; y: number; radius: number } | null => latest?.entities.find((e) => e.id === id) ?? null;

  const report: Report = { turnedBack: 0, attackModeAfterEscape: false, staleViews: 0, serverAttacksAfterCast: 0, serverOrderAttackAtEnd: false, endDistance: 0 };
  const OPEN = 1000;
  const ESCAPE = 3000;
  const STALL: [number, number] = [ESCAPE + 20, ESCAPE + 420];
  let opened = false;
  let escaped = false;
  let walked = false;
  let castApplied = -1;
  let castSeq = -1;
  let farthest = 0;
  // A released basic attack starts the attack timer anew.
  let ready = me.atkReadyTick;
  const ticked = (): void => {
    if (castApplied >= 0 && world.tick > castApplied + 1 && me.atkReadyTick > ready) report.serverAttacksAfterCast++;
    ready = me.atkReadyTick;
  };
  for (let ms = 0; ms <= 8000; ms += FRAME) {
    if (ms > STALL[0] && ms < STALL[1]) continue;
    for (const m of link.advance(ms, ticked, (cmd, env) => {
      if (cmd.type !== "cast") return;
      castApplied = (env.window + 1) * ctx.windowTicks;
      castSeq = env.seq;
    })) {
      if (m.ack) {
        predictor.ack(m.ack.n, m.ack.applies, m.ack.seq);
        gate.ack(m.ack.n, m.ack.applies);
      }
      if (!m.view) continue;
      assert.ok(!m.view.events.some((ev) => ev.type === "rejected" && ev.seq === castSeq), "the core accepted the escape");
      latest = m.view;
      timeline.push(m.view, m.at);
      predictor.onView(m.view);
      if (escaped && m.view.self.order === "attack") report.staleViews++;
      const follow = followAttackMove(m.view.self, m.view.tick, timeline.now(ms), gate, predictor);
      if (follow?.kind === "attack") predictor.adoptAttack(follow.target);
      else if (follow?.kind === "move") predictor.adoptMove(follow.x, follow.y);
      else if (follow?.kind === "stand") predictor.endOrder();
    }
    const est = timeline.now(ms);
    const enemy = latest?.entities.find((e) => e.kind === "operative" && e.team !== latest?.team);
    if (!opened && ms >= OPEN && enemy) {
      opened = true;
      if (opening === "attack") {
        const n = link.send(ms, { type: "attack", target: enemy.id });
        predictor.issueAttack(n, enemy.id, est);
        gate.ordered(n, est);
      } else {
        const n = link.send(ms, { type: "attackMove", x: mid.x + ux * 4, y: mid.y + uy * 4 });
        predictor.issueMove(n, mid.x + ux * 4, mid.y + uy * 4, est);
        gate.ordered(n, est);
      }
    }
    if (!escaped && ms >= ESCAPE) {
      escaped = true;
      assert.equal(predictor.mode, "attack", "the fight is on when the escape is pressed");
      // What Game.escaped does for a cast whose shape is a movement.
      const n = link.send(ms, { type: "cast", program: "dash", x: mid.x - ux * 20, y: mid.y - uy * 20 });
      predictor.endOrder();
      gate.ordered(n, est);
    }
    if (walkOn && escaped && !walked && ms >= ESCAPE + 120) {
      walked = true;
      const n = link.send(ms, { type: "move", x: mid.x - ux * 16, y: mid.y - uy * 16 });
      predictor.issueMove(n, mid.x - ux * 16, mid.y - uy * 16, est);
      gate.ordered(n, est);
    }
    predictor.update(est, FRAME, lookup);
    if (escaped) {
      if (predictor.mode === "attack") report.attackModeAfterEscape = true;
      const d = Math.hypot(predictor.visualX - foe.x, predictor.visualY - foe.y);
      farthest = Math.max(farthest, d);
      report.turnedBack = Math.max(report.turnedBack, farthest - d);
    }
  }
  report.serverOrderAttackAtEnd = me.order === ORDER_ATTACK;
  report.endDistance = Math.hypot(me.x - foe.x, me.y - foe.y);
  return report;
}

for (const opening of ["attack", "attackMove"] as const) {
  for (const walkOn of [false, true]) {
    test(`escape under lag (${opening}${walkOn ? ", then a move click" : ""}): the figure does not turn round to its old target`, () => {
      const r = play(opening, walkOn);
      assert.ok(r.staleViews > 0, "views that still showed the attack arrived after the escape");
      assert.equal(r.attackModeAfterEscape, false, "the prediction never attacks again");
      assert.ok(r.turnedBack < 0.5, `the drawn figure did not walk back (${r.turnedBack.toFixed(2)} m)`);
      assert.equal(r.serverAttacksAfterCast, 0, "the server's Operative fired no shot after the escape took effect");
      assert.equal(r.serverOrderAttackAtEnd, false);
      assert.ok(r.endDistance > (walkOn ? 14 : 10), `it ended away from the enemy (${r.endDistance.toFixed(1)} m)`);
    });
  }
}
