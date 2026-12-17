// The fault seen in play: a figure sometimes walked back after a movement outwards,
// after a gap closer towards a wall, away from the enemy for example. The real rules core against the client's order
// handling (prediction, order gate, attack-move following), over a link with and without lag: every kind of dash
// and blink, towards the lane's wall (cut short there) and into open ground, with no order, a walk, an attack or
// an attack-move standing when it is cast. From the cast on the drawn figure never comes back towards where it
// was, and the server's figure stands where the gap closer ended.
import assert from "node:assert/strict";
import { test } from "node:test";
import type { Command, PlayerView } from "@cyberlane/protocol";
import { commitBuild } from "@cyberlane/sim";
import { Nav } from "../src/game/nav.ts";
import { followAttackMove, OrderGate } from "../src/game/orderGate.ts";
import { Predictor } from "../src/game/predict.ts";
import { Timeline } from "../src/game/timeline.ts";
import { FRAME, LagLink } from "./lagLink.ts";

const CLOSERS: Record<string, Record<string, unknown>> = {
  dash: { block: "mob.dash", distance: 12, speed: 30, toward: "aim" },
  "dash away from the aim": { block: "mob.dash", distance: 12, speed: 30, toward: "away" },
  leap: { block: "mob.leap", distance: 12, speed: 25 },
  blink: { block: "mob.blink", distance: 12 },
};
const OPENINGS = ["no order", "a walk", "an attack", "an attack-move"] as const;
const CAST = 1600;
const END = 4000;

interface Result {
  /** Largest distance the drawn figure came back towards the place of the cast. */
  backtrack: number;
  /** How far the server's figure moved after the gap closer had ended. */
  serverDrift: number;
  /** How far the gap closer took the server's figure. */
  travelled: number;
}

function play(closer: string, opening: (typeof OPENINGS)[number], wall: boolean, lagMs: number): Result {
  const link = new LagLink(lagMs);
  const { ctx, world, me, ux, uy } = link;
  world.players[0].credits = 1000000;
  const program = { id: "gap", root: { block: "act.active", charges: { block: "act.charges", max: 1, sources: [{ block: "rch.time", seconds: 10 }] }, do: [CLOSERS[closer]] } };
  assert.ok(commitBuild(ctx, world, 0, { augments: {}, programs: [program as never] }).ok);
  for (const ps of world.players[0].programs) ps.charges = ps.prog.maxCharges;
  link.put(me, -3);
  link.put(link.foe, 2);

  const predictor = new Predictor(new Nav(ctx.map, ctx.balance, "A"));
  const gate = new OrderGate();
  const timeline = new Timeline(30, ctx.windowTicks);
  let latest: PlayerView | null = null;
  const lookup = (id: number): { x: number; y: number; radius: number } | null => latest?.entities.find((e) => e.id === id) ?? null;
  const order = (ms: number, cmd: Command, est: number): void => {
    const n = link.send(ms, cmd);
    if (cmd.type === "attack") predictor.issueAttack(n, cmd.target, est);
    else if (cmd.type === "move" || cmd.type === "attackMove") predictor.issueMove(n, cmd.x, cmd.y, est);
    gate.ordered(n, est);
  };

  const result: Result = { backtrack: 0, serverDrift: 0, travelled: 0 };
  let opened = false;
  let cast: { x: number; y: number } | null = null;
  let farthest = 0;
  let landed: { x: number; y: number } | null = null;
  let castApplied = -1;
  const ticked = (): void => {
    if (castApplied < 0 || world.tick <= castApplied || me.dispTicks > 0) return;
    if (!landed) landed = { x: me.x, y: me.y };
    result.serverDrift = Math.max(result.serverDrift, Math.hypot(me.x - landed.x, me.y - landed.y));
  };
  for (let ms = 0; ms <= END; ms += FRAME) {
    for (const m of link.advance(ms, ticked, (cmd, env) => {
      if (cmd.type === "cast") castApplied = (env.window + 1) * ctx.windowTicks;
    })) {
      if (m.ack) {
        predictor.ack(m.ack.n, m.ack.applies, m.ack.seq);
        gate.ack(m.ack.n, m.ack.applies);
      }
      if (!m.view) continue;
      latest = m.view;
      timeline.push(m.view, m.at);
      predictor.onView(m.view);
      const follow = followAttackMove(m.view.self, m.view.tick, timeline.now(ms), gate, predictor);
      if (follow?.kind === "attack") predictor.adoptAttack(follow.target);
      else if (follow?.kind === "move") predictor.adoptMove(follow.x, follow.y);
      else if (follow?.kind === "stand") predictor.endOrder();
    }
    const est = timeline.now(ms);
    const enemy = latest?.entities.find((e) => e.kind === "operative" && e.team !== latest?.team);
    if (!opened && ms >= 1000 && enemy) {
      opened = true;
      // The walk and the attack-move aim past the enemy: after a gap closer away, that point lies behind.
      const past = link.at(12);
      if (opening === "a walk") order(ms, { type: "move", x: past.x, y: past.y }, est);
      else if (opening === "an attack") order(ms, { type: "attack", target: enemy.id, keep: true }, est);
      else if (opening === "an attack-move") order(ms, { type: "attackMove", x: past.x, y: past.y }, est);
    }
    if (!cast && ms >= CAST) {
      cast = { x: predictor.visualX, y: predictor.visualY };
      // Towards the wall beside the lane, or back along the lane, away from the enemy; "away" aims the other way.
      const sign = closer.endsWith("away from the aim") ? -1 : 1;
      const dx = (wall ? -uy : -ux) * sign * 12;
      const dy = (wall ? ux : -uy) * sign * 12;
      const n = link.send(ms, { type: "cast", program: "gap", x: predictor.x + dx, y: predictor.y + dy });
      // What Game.escaped does for a cast whose shape is a movement.
      predictor.endOrder();
      gate.ordered(n, est);
    }
    predictor.update(est, FRAME, lookup);
    if (cast) {
      const d = Math.hypot(predictor.visualX - cast.x, predictor.visualY - cast.y);
      farthest = Math.max(farthest, d);
      result.backtrack = Math.max(result.backtrack, farthest - d);
    }
  }
  result.travelled = landed ? Math.hypot((landed as { x: number }).x - (cast?.x ?? 0), (landed as { y: number }).y - (cast?.y ?? 0)) : 0;
  return result;
}

for (const closer of Object.keys(CLOSERS)) {
  test(`gap closer (${closer}): towards a wall and into open ground, under every standing order, with and without lag, nothing walks the figure back`, () => {
    const failed: string[] = [];
    for (const opening of OPENINGS) {
      for (const wall of [true, false]) {
        for (const lagMs of [0, 150]) {
          const r = play(closer, opening, wall, lagMs);
          const name = `${opening}, ${wall ? "towards the wall" : "into open ground"}, ${lagMs} ms`;
          if (r.travelled < 4) failed.push(`${name}: the gap closer took the figure only ${r.travelled.toFixed(2)} m`);
          if (r.backtrack > 0.3) failed.push(`${name}: the drawn figure came back ${r.backtrack.toFixed(2)} m`);
          if (r.serverDrift > 0.05) failed.push(`${name}: the server's figure moved ${r.serverDrift.toFixed(2)} m after it landed`);
        }
      }
    }
    assert.deepEqual(failed, []);
  });
}
