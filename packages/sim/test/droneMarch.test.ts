// The fault seen in play: single Drones stood still, or, after attacking an Operative that then vanished into
// the brush, briefly walked back along the lane. A lane Drone without a target marches forward from where it
// is: it never walks back along the lane and never stands idle. Staged on the test map, then watched over whole
// waves on the real maps, with an Operative that baits the Drones off the lane and vanishes.
import assert from "node:assert/strict";
import { test } from "node:test";
import type { Entity, MatchContext, World } from "../src/index.ts";
import { createContext, createDrone, createWorld, getEntity, inAttackRange, refreshDerived, step } from "../src/index.ts";
import { isNav } from "../src/world/grid.ts";
import { routeProgress } from "../src/systems/drones.ts";
import { loadBalance, loadMap, loadModes, operative, place, run, scene } from "./helpers.ts";

/** Metres a Drone without a target may lose along its lane (bodies push each other a little). */
const BACK_TOLERANCE = 0.75;
/** Ticks a Drone may stand without a reason (a body in the way clears within this). */
const IDLE_TICKS = 45;

interface Watch {
  /** Furthest progress along the route since the Drone was last without a target. */
  best: number;
  still: number;
  x: number;
  y: number;
}

interface Finding {
  tick: number;
  id: number;
  what: string;
}

/** Watches every lane Drone for one tick that has just been stepped. */
function watch(ctx: MatchContext, world: World, seen: Map<number, Watch>, findings: Finding[]): void {
  for (const d of world.entities) {
    if (d.kind !== "drone" || d.isSummon || d.lane < 0 || !d.alive || d.removed) continue;
    const route = ctx.routes[d.team][d.lane];
    const prog = routeProgress(route, d.x, d.y);
    let w = seen.get(d.id);
    if (!w) {
      w = { best: prog, still: 0, x: d.x, y: d.y };
      seen.set(d.id, w);
    }
    const t = getEntity(world, d.targetId);
    const atEnd = d.routeIdx >= route.length / 2;
    const held = d.cc !== 0 || world.tick < d.busyUntil || d.dispTicks > 0;
    if (t || held) {
      // In a fight the Drone goes where its target is; the march is measured again from where the fight ends.
      w.best = -1;
    } else {
      if (w.best < 0) w.best = prog;
      if (prog < w.best - BACK_TOLERANCE) {
        findings.push({ tick: world.tick, id: d.id, what: `walked back ${(w.best - prog).toFixed(2)} m without a target at (${d.x.toFixed(1)}, ${d.y.toFixed(1)}), route point ${d.routeIdx}` });
        w.best = prog;
      }
      w.best = Math.max(w.best, prog);
    }
    const fighting = t !== undefined && inAttackRange(d, t);
    if (d.x === w.x && d.y === w.y && !fighting && !atEnd && !held) w.still++;
    else w.still = 0;
    if (w.still === IDLE_TICKS) {
      findings.push({ tick: world.tick, id: d.id, what: `stood still for ${IDLE_TICKS} ticks at (${d.x.toFixed(1)}, ${d.y.toFixed(1)}), target ${t ? `${t.kind} ${t.id} at (${t.x.toFixed(1)}, ${t.y.toFixed(1)})` : "none"}, route point ${d.routeIdx}` });
    }
    w.x = d.x;
    w.y = d.y;
  }
}

function report(findings: Finding[]): string {
  return findings.slice(0, 8).map((f) => `tick ${f.tick} Drone ${f.id}: ${f.what}`).join("\n");
}

test("drone march: a Drone baited off the lane goes on forward when its target vanishes, on the test map", () => {
  const s = scene();
  const d = createDrone(s.ctx, s.world, 0, 0, "melee", 14, 20);
  const foe = operative(s, 2);
  foe.maxHp = foe.hp = 1000000;
  while (d.x < 24) run(s, 1);
  // The Operative shows itself ahead and to the side; the Drone leaves the middle of the lane for it.
  place(s, foe, 36, 25.5);
  for (let i = 0; i < 30 * 8 && !(d.targetId === foe.id && inAttackRange(d, foe)); i++) run(s, 1);
  assert.equal(d.targetId, foe.id, "the Drone took the Operative");
  // It backs off along the lane's edge, and the Drone follows it past several route points.
  place(s, foe, 43, 25.5);
  for (let i = 0; i < 30 * 8 && !inAttackRange(d, foe); i++) run(s, 1);
  assert.equal(d.targetId, foe.id);
  assert.ok(Math.abs(d.y - 20) > 3 && d.x > 40, `the Drone followed along the lane's edge (${d.x.toFixed(1)}, ${d.y.toFixed(1)})`);
  // The Operative vanishes (out of reach and out of sight).
  place(s, foe, 74, 22);
  const route = s.ctx.routes[0][0];
  const from = routeProgress(route, d.x, d.y);
  let least = from;
  for (let i = 0; i < 30 * 4; i++) {
    run(s, 1);
    least = Math.min(least, routeProgress(route, d.x, d.y));
  }
  assert.ok(least > from - 0.1, `the Drone never walked back along the lane (lost ${(from - least).toFixed(2)} m)`);
  assert.ok(routeProgress(route, d.x, d.y) > from + 1, "and marched on, towards the enemy Node ahead");
});

test("drone march: a unit behind a wall is no target; the Drone marches on instead of standing at the wall", () => {
  const s = scene();
  // The alley above the lane is separated from it by a wall between x = 34 and x = 46. Team A sees the
  // Operative in the alley through a Drone standing in the alley's mouth; the Drone on the lane's upper edge
  // has it within its acquisition range, with the wall in between.
  const scout = createDrone(s.ctx, s.world, 0, 0, "melee", 34, 7);
  scout.speed = 0;
  scout.atkDamage = 0;
  const foe = operative(s, 2);
  foe.maxHp = foe.hp = 1000000;
  place(s, foe, 40, 7.5);
  const d = createDrone(s.ctx, s.world, 0, 0, "melee", 38, 15);
  const findings: Finding[] = [];
  const seen = new Map<number, Watch>();
  let targeted = false;
  for (let i = 0; i < 30 * 12; i++) {
    run(s, 1);
    watch(s.ctx, s.world, seen, findings);
    targeted ||= d.targetId === foe.id;
  }
  assert.equal(targeted, false, "the Drone did not take the Operative behind the wall");
  const mine = findings.filter((f) => f.id === d.id);
  assert.equal(mine.length, 0, report(mine));
  assert.ok(d.x > 41, `the Drone marched on (it is at ${d.x.toFixed(1)}, ${d.y.toFixed(1)})`);
});

function realMatch(mapId: string, modeId: string): { ctx: MatchContext; world: World } {
  const ctx = createContext(loadMap(mapId), loadBalance(), loadModes()[modeId]);
  return { ctx, world: createWorld(ctx, 1) };
}

for (const [mapId, modeId] of [["backstreet", "1v1"], ["district", "4v4"]] as const) {
  test(`drone march: four minutes of waves on ${mapId}, nobody playing: no Drone stands idle or walks back`, () => {
    const { ctx, world } = realMatch(mapId, modeId);
    const findings: Finding[] = [];
    const seen = new Map<number, Watch>();
    for (let i = 0; i < 30 * 240; i++) {
      step(ctx, world);
      watch(ctx, world, seen, findings);
    }
    assert.ok(seen.size > 20, "waves were watched");
    assert.equal(findings.length, 0, report(findings));
  });

  test(`drone march: an Operative baits team B's Drones off the lane on ${mapId} and vanishes, again and again`, () => {
    const { ctx, world } = realMatch(mapId, modeId);
    const me = getEntity(world, world.players[0].entityId) as Entity;
    const home = { x: me.x, y: me.y };
    const put = (x: number, y: number): void => {
      me.x = me.prevX = x;
      me.y = me.prevY = y;
      me.path = [];
      me.pathIdx = 0;
      refreshDerived(ctx, world);
    };
    const findings: Finding[] = [];
    const seen = new Map<number, Watch>();
    let baits = 0;
    // The baits keep their place in the wave rhythm: counted as if the first wave came at 10 s, the time the
    // schedule was set up with (the first wave comes later since 2026-11-23).
    const shift = ctx.rules.drones.firstWave - 10 * ctx.rules.tickRate;
    for (let i = 0; i < 30 * 200 + shift; i++) {
      // Team A's own Drones are taken out, so that team B's wave meets nobody but the Operative.
      for (const e of world.entities) {
        if (e.kind === "drone" && e.team === 0 && !e.isSummon && e.lane >= 0 && e.alive) {
          e.alive = false;
          e.removed = true;
        }
      }
      me.hp = me.maxHp;
      const t = world.tick - shift;
      const phase = t < 0 ? -1 : t % 300;
      if (phase === 0) {
        // Shows itself ahead of the lead Drone of a lane, well to the side of the lane.
        const lane = (t / 300) % ctx.routes[1].length;
        const route = ctx.routes[1][lane];
        let lead: Entity | undefined;
        let leadProg = -1;
        for (const e of world.entities) {
          if (e.kind !== "drone" || e.team !== 1 || e.lane !== lane || !e.alive || e.removed) continue;
          const p = routeProgress(route, e.x, e.y);
          if (p > leadProg) {
            leadProg = p;
            lead = e;
          }
        }
        const k = lead ? Math.min(route.length / 2 - 2, lead.routeIdx) : -1;
        if (lead && k >= 1) {
          const ux = route[k * 2] - route[k * 2 - 2];
          const uy = route[k * 2 + 1] - route[k * 2 - 1];
          const len = Math.hypot(ux, uy) || 1;
          const side = baits % 2 === 0 ? 1 : -1;
          for (const lateral of [7, 6, 5, 4, 3]) {
            const x = lead.x + (ux / len) * 5 - (uy / len) * lateral * side;
            const y = lead.y + (uy / len) * 5 + (ux / len) * lateral * side;
            if (!isNav(ctx.grid, x, y, me.radius)) continue;
            put(x, y);
            baits++;
            break;
          }
        }
      } else if (phase === 120) {
        put(home.x, home.y);
      }
      step(ctx, world);
      watch(ctx, world, seen, findings);
    }
    assert.ok(baits >= 8, `the Operative baited ${baits} times`);
    assert.equal(findings.length, 0, report(findings));
  });
}
