// The fault seen in play: a figure that was attacked did nothing; it should attack by itself
// when it merely stands. The rules core makes an Operative without an order stand guard (sim
// systems/orders.ts); here the real core runs against the client's order handling over a connection with 150 ms
// delay and up to 150 ms jitter. The player gives no order at all: the drawn figure must follow the target the
// server's figure took by itself, walk with it, and stand again when the core lets the target go.
import assert from "node:assert/strict";
import { test } from "node:test";
import type { PlayerView } from "@cyberlane/protocol";
import { ORDER_ATTACK, ORDER_NONE, applyDamage } from "@cyberlane/sim";
import { Nav } from "../src/game/nav.ts";
import { followAttackMove, OrderGate } from "../src/game/orderGate.ts";
import { Predictor } from "../src/game/predict.ts";
import { Timeline } from "../src/game/timeline.ts";
import { FRAME, LagLink } from "./lagLink.ts";

test("guard under lag: the drawn figure follows the target the server's figure took by itself, and stands when it is let go", () => {
  const link = new LagLink();
  const { ctx, world, me, foe } = link;
  // 9 m apart along the lane: out of attack range, within what the guard's leash reaches. The enemy holds.
  link.put(me, -3);
  link.put(foe, 6);
  foe.hold = true;
  const startX = me.x;
  const startY = me.y;

  const predictor = new Predictor(new Nav(ctx.map, ctx.balance, "A"));
  const gate = new OrderGate();
  const timeline = new Timeline(30, ctx.windowTicks);
  let latest: PlayerView | null = null;
  const lookup = (id: number): { x: number; y: number; radius: number } | null => latest?.entities.find((e) => e.id === id) ?? null;

  const HIT = 30;
  const AWAY = 150;
  let serverAttacked = false;
  const ticked = (): void => {
    // The enemy hits once, a second into the match; four seconds later it is far out of the leash's reach.
    if (world.tick === HIT) {
      applyDamage(ctx, world, me, {
        targetId: me.id,
        amount: 5,
        type: "override",
        sourceKind: "basicAttack",
        attackerId: foe.id,
        attackerTeam: foe.team,
        attackerSeat: foe.seat,
        programId: null,
        tick: world.tick,
      });
    }
    if (world.tick === AWAY) link.put(foe, 20);
    if (me.order === ORDER_ATTACK && me.targetId === foe.id) serverAttacked = true;
  };
  let followed = false;
  let widest = 0;
  let midGap = -1;
  let midMode = "";
  for (let ms = 0; ms <= 9000; ms += FRAME) {
    for (const m of link.advance(ms, ticked)) {
      if (!m.view) continue;
      latest = m.view;
      timeline.push(m.view, m.at);
      predictor.onView(m.view);
      const follow = followAttackMove(m.view.self, m.view.tick, timeline.now(ms), gate, predictor);
      if (follow?.kind === "attack") {
        predictor.adoptAttack(follow.target);
        followed = true;
      } else if (follow?.kind === "move") predictor.adoptMove(follow.x, follow.y);
      else if (follow?.kind === "stand") predictor.endOrder();
    }
    predictor.update(timeline.now(ms), FRAME, lookup);
    if (latest) widest = Math.max(widest, Math.hypot(predictor.x - latest.self.x, predictor.y - latest.self.y));
    if (midGap < 0 && ms >= 4500) {
      midGap = Math.hypot(predictor.x - me.x, predictor.y - me.y);
      midMode = predictor.mode;
    }
  }
  assert.ok(serverAttacked, "the server's figure answered the attacker without an order");
  assert.ok(followed, "the prediction took the target over from the view");
  assert.equal(midMode, "attack", "while the server's figure fights, the drawn one does");
  assert.ok(midGap < 0.5, `fighting, the drawn figure is where the server's is (${midGap.toFixed(2)} m)`);
  const walked = Math.hypot(me.x - startX, me.y - startY);
  assert.ok(walked > 2 && walked <= ctx.rules.guard.leash, `the server's figure went ${walked.toFixed(2)} m from its place`);
  assert.equal(me.order, ORDER_NONE, "the attacker out of reach was let go");
  assert.equal(predictor.mode, "idle", "and the drawn figure stands too");
  const gap = Math.hypot(predictor.x - me.x, predictor.y - me.y);
  assert.ok(gap < 0.3, `where the server's figure stands (${gap.toFixed(2)} m)`);
  assert.ok(widest < 2.5, `the drawn figure never left the server's by more than the lag allows (${widest.toFixed(2)} m)`);
});
