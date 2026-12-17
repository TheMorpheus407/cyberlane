// Unit tests for pure per-Operative attack & cast visual profiles and the pooled FigureFxPlanner.
import assert from "node:assert/strict";
import fs from "node:fs";
import path from "node:path";
import { test } from "node:test";
import { FIGURES } from "@cyberlane/protocol";
import { SOUNDS } from "../src/audio/soundMap.ts";
import { TEAM_COLOR } from "../src/game/colors.ts";
import { BURST_CODE, castKindOf, FIGURE_FX, figureFxOf } from "../src/game/figureFx/catalog.ts";
import { sampleChainHop, sampleTrailPath } from "../src/game/figureFx/arcPaths.ts";
import { FigureFxPlanner, MAX_CHAIN_ARCS, MAX_SPLIT_BOLTS, MAX_TRAILS } from "../src/game/figureFx/planner.ts";
import type { CastFxSpec, CastKind } from "../src/game/figureFx/types.ts";

const CAST_KINDS: CastKind[] = ["line", "cone", "circle", "target", "move", "self"];

function glbNodeNames(id: string): Set<string> {
  const glbPath = path.resolve(import.meta.dirname, `../../../art/models/operatives/${id}/${id}.glb`);
  const buf = fs.readFileSync(glbPath);
  const jsonLen = buf.readUInt32LE(12);
  const gltf = JSON.parse(buf.subarray(20, 20 + jsonLen).toString("utf8")) as { nodes?: { name?: string }[] };
  return new Set((gltf.nodes ?? []).map((n) => n.name).filter((n): n is string => Boolean(n)));
}

test("all ten Operatives have unique visual profiles, real GLB muzzle bones, distinct bolts/bursts, and valid cues", () => {
  assert.deepEqual(Object.keys(FIGURE_FX).sort(), [...FIGURES].sort());
  const styles = new Set<number>();
  const bursts = new Set<string>();
  const cues = new Set<string>();

  for (const id of FIGURES) {
    const p = figureFxOf(id);
    assert.ok(p, `profile for ${id}`);
    assert.equal(p.id, id);
    assert.notEqual(p.accentHex, TEAM_COLOR.A, `${id} accent must not use team A magenta`);
    assert.notEqual(p.accentHex, TEAM_COLOR.B, `${id} accent must not use team B lime`);
    assert.ok(!styles.has(p.shot.styleId), `unique shot styleId for ${id}`);
    styles.add(p.shot.styleId);
    assert.ok(!bursts.has(p.muzzleBurst.kind), `unique muzzle burst for ${id}`);
    bursts.add(p.muzzleBurst.kind);
    assert.ok(p.muzzleBurst.kind in BURST_CODE);
    assert.ok(p.impact.kind in BURST_CODE);
    assert.ok(p.cueId in SOUNDS, `cue ${p.cueId} in SOUNDS`);
    assert.ok(!cues.has(p.cueId), `unique cueId for ${id}`);
    cues.add(p.cueId);

    const nodes = glbNodeNames(id);
    assert.ok(nodes.has(p.muzzle.bone), `${id} muzzle bone "${p.muzzle.bone}" exists in ${id}.glb`);
    if (p.muzzle.secondaryBone) {
      assert.ok(nodes.has(p.muzzle.secondaryBone), `${id} secondary bone "${p.muzzle.secondaryBone}" exists in ${id}.glb`);
    }
    for (const trail of [p.rangedTrail, p.meleeTrail]) {
      if (trail) assert.ok(nodes.has(trail.bone), `${id} attack trail bone "${trail.bone}" exists in ${id}.glb`);
    }

    for (const kind of CAST_KINDS) {
      const c: CastFxSpec = p.casts[kind];
      assert.ok(c, `${id} has cast profile ${kind}`);
      assert.ok(c.burst in BURST_CODE);
      if (!c.trail) continue;
      assert.ok(nodes.has(c.trail.bone), `${id} cast ${kind} trail bone "${c.trail.bone}" exists in ${id}.glb`);
      assert.ok(c.trail.duration > 0.15 && c.trail.width > 0.1);
    }
  }
  assert.equal(styles.size, 10);
  assert.equal(bursts.size, 10);
});

test("castKindOf normalizes all Program delivery shapes and fallback aims cleanly", () => {
  assert.equal(castKindOf("line", "point"), "line");
  assert.equal(castKindOf("cone", "point"), "cone");
  assert.equal(castKindOf("circle", "point"), "circle");
  assert.equal(castKindOf("target", "enemy"), "target");
  assert.equal(castKindOf("move", "point"), "move");
  assert.equal(castKindOf("nova", "none"), "self");
  assert.equal(castKindOf("self", "none"), "self");
  assert.equal(castKindOf("", "enemy"), "target");
  assert.equal(castKindOf("", "ally"), "target");
  assert.equal(castKindOf("", "point"), "circle");
  assert.equal(castKindOf("", "none"), "self");
});

test("FigureFxPlanner pools trails, split-volley bolts, charges, and chain arcs without exceeding fixed capacities", () => {
  const planner = new FigureFxPlanner();
  // Exceed pool sizes intentionally to verify ring-buffer reuse without array growth.
  for (let i = 0; i < MAX_TRAILS + 10; i++) {
    planner.startAttackTrail(1.0, i, "sudo", i % 2 === 0 ? "ranged" : "melee", TEAM_COLOR.A, 0, 0, 1, 0, { x: 0.5, h: 1.4, y: 0.2 });
  }
  assert.equal(planner.trails.length, MAX_TRAILS);
  assert.equal(planner.stats.trails, MAX_TRAILS + 10);
  const tr = planner.trails[0];
  assert.equal(tr.bone, "spring_tail_end");
  assert.equal(tr.sampleCount, 1);
  // Deduplicates tiny bone jitter while recording real movement.
  planner.pushSample(tr, 0.501, 1.4, 0.2);
  assert.equal(tr.sampleCount, 1);
  planner.pushSample(tr, 0.9, 1.45, 0.4);
  assert.equal(tr.sampleCount, 2);
  // Trails expire cleanly after duration.
  planner.update(1.5, 0.5);
  assert.ok(planner.trails.every((slot) => !slot.active));

  // Named passive hook 1: Split Volley extra bolts leave from the same muzzle bone and fly toward extra targets.
  const spawned = planner.triggerSplitVolley(
    2.0,
    7,
    "sudo",
    TEAM_COLOR.A,
    { x: 1, h: 1.4, y: 2 },
    [
      { id: 101, x: 6, h: 0.6, y: 3 },
      { id: 102, x: 5, h: 0.6, y: 0 },
    ],
    25,
  );
  assert.equal(spawned, 2);
  assert.equal(planner.splitBolts.length, MAX_SPLIT_BOLTS);
  assert.equal(planner.splitBolts.filter((b) => b.active).length, 2);
  planner.update(2.05, 0.05);
  assert.ok(planner.splitBolts[0].travel > 0.5);
  planner.update(3.0, 0.95);
  assert.equal(planner.splitBolts.filter((b) => b.active).length, 0);

  // Named passive hook 2: Weapon charge glow + jumping chain arc.
  planner.setWeaponCharge(3.0, 7, "sudo", TEAM_COLOR.A, 1.0);
  assert.equal(planner.charges.get(7)?.bone, "spring_tail_end");
  assert.equal(planner.charges.get(7)?.level, 1.0);
  const arc = planner.triggerChainArc(3.1, "sudo", TEAM_COLOR.A, [
    { x: 1, h: 1.4, y: 2 },
    { x: 5, h: 0.7, y: 2.2 },
    { x: 7, h: 0.7, y: 1.0 },
  ]);
  assert.ok(arc && arc.active && arc.hopCount === 3);
  assert.equal(planner.chainArcs.length, MAX_CHAIN_ARCS);
  planner.update(3.5, 0.4);
  assert.ok(!arc.active);
  // Stale charge expires after decay window.
  planner.update(12.0, 8.5);
  assert.equal(planner.charges.size, 0);
});

test("event-driven adapters fire split-volley and chain-arc visuals from simultaneous basic-attack events", () => {
  const planner = new FigureFxPlanner();
  const muzzle = { x: 0, h: 1.4, y: 0 };
  // Two basic attacks from unit 7 on tick 100 targeting enemies 10 and 11 -> secondary launches split bolt.
  planner.observeBasicAttack(
    { now: 1.0, tick: 100, unitId: 7, figureId: "sudo", teamColor: TEAM_COLOR.A, muzzle, primaryTargetId: 10 },
    { id: 10, x: 5, h: 0.6, y: 0 },
  );
  assert.equal(planner.stats.splitBolts, 0);
  planner.observeBasicAttack(
    { now: 1.0, tick: 100, unitId: 7, figureId: "sudo", teamColor: TEAM_COLOR.A, muzzle, primaryTargetId: 11 },
    { id: 11, x: 6, h: 0.6, y: 2 },
  );
  assert.equal(planner.stats.splitBolts, 1);

  // Two basicAttack damage events on tick 106 hitting targets 10 and 11 -> jumping chain arc + consumes charge.
  planner.setWeaponCharge(1.2, 7, "sudo", TEAM_COLOR.A, 1);
  assert.equal(planner.observeBasicDamage(1.3, 106, 7, "sudo", TEAM_COLOR.A, 10, 5, 0.6, 0), false);
  assert.equal(planner.observeBasicDamage(1.3, 106, 7, "sudo", TEAM_COLOR.A, 11, 6, 0.6, 2), true);
  assert.equal(planner.stats.chainArcs, 1);
  assert.equal(planner.charges.has(7), false);
});

test("SUDO traces consecutive spinner positions and connects chain hops", () => {
  const planner = new FigureFxPlanner();
  const tr = planner.startAttackTrail(1.0, 1, "sudo", "ranged", TEAM_COLOR.A, 0, 0, 1, 0);
  assert.ok(tr);
  const px = new Float32Array(20), ph = new Float32Array(20), py = new Float32Array(20);
  assert.equal(sampleTrailPath(tr, 0, 14, px, ph, py), 0);
  planner.pushSample(tr, -1, 1, -2);
  planner.pushSample(tr, 0, 2.25, -1);
  planner.pushSample(tr, 1, 1.75, 2);
  assert.equal(sampleTrailPath(tr, 0.25, 14, px, ph, py), 3);
  assert.deepEqual([...px.slice(0, 3)], [-1, 0, 1]);
  assert.deepEqual([...ph.slice(0, 3)], [1, 2.25, 1.75]);
  assert.deepEqual([...py.slice(0, 3)], [-2, -1, 2]);
  // With 4+ live spinner samples, Catmull-Rom subdivision produces a smooth curved ribbon between endpoints.
  planner.pushSample(tr, 2, 1.1, 3);
  const smoothCount = sampleTrailPath(tr, 0.25, 14, px, ph, py);
  assert.ok(smoothCount >= 8 && smoothCount <= 15, `smooth curved count=${smoothCount}`);
  assert.ok(Math.abs(px[0] - -1) < 1e-6 && Math.abs(px[smoothCount - 1] - 2) < 1e-6);

  const arc = planner.triggerChainArc(1.0, "sudo", TEAM_COLOR.A, [{ x: 0, h: 1.2, y: 0 }, { x: 4, h: 0.8, y: 1 }]);
  assert.ok(arc);
  const hn = sampleChainHop(arc, 0, 0.1, 6, px, ph, py);
  assert.equal(hn, 7);
  assert.ok(Math.abs(px[0] - 0) < 1e-6 && Math.abs(px[6] - 4) < 1e-6);
});

test("HUSH melee trail tracks live socket_hand_r samples directly at the striking hand height while non-melee trails stay analytic", () => {
  const planner = new FigureFxPlanner();
  const melee = planner.startAttackTrail(1.0, 2, "hush", "melee", TEAM_COLOR.A, 10, 20, 1, 0, { x: 10.2, h: 2.2, y: 20.1 }, 0);
  assert.ok(melee);
  assert.equal(melee.bone, "socket_hand_r");
  assert.equal(melee.trackBone, true);
  assert.equal(melee.trackMaxAge, 0.5);
  assert.equal(melee.trackMaxHeight, Infinity);
  assert.equal(melee.trackReversalMinStep, 0.04);
  planner.pushSample(melee, 10.6, 1.85, 20.0);
  planner.pushSample(melee, 11.0, 1.48, 19.95);
  planner.pushSample(melee, 11.15, 1.32, 19.92);
  const px = new Float32Array(28), ph = new Float32Array(28), py = new Float32Array(28);
  const count = sampleTrailPath(melee, 0.30, 22, px, ph, py);
  assert.ok(count >= 10, `expected smooth Catmull-Rom count, got ${count}`);
  assert.ok(Math.abs(px[0] - 10.2) < 1e-6 && Math.abs(ph[0] - 2.2) < 1e-6);
  assert.ok(Math.abs(px[count - 1] - 11.15) < 1e-6 && Math.abs(ph[count - 1] - 1.32) < 1e-6);

  // HUSH ranged and casts stay analytic (`trackBone === false`), untouched by melee bone tracking.
  const ranged = planner.startAttackTrail(1.0, 2, "hush", "ranged", TEAM_COLOR.A, 10, 20, 1, 0);
  const circle = planner.startCastTrail(1.0, 2, "hush", "circle", TEAM_COLOR.A, 10, 20, 1, 0);
  assert.ok(ranged && ranged.trackBone === false);
  assert.ok(circle && circle.trackBone === false);
});


test("LUX gesture trails are drawn by her own kit on her sockets, so the planner starts none for her", () => {
  const planner = new FigureFxPlanner();
  assert.equal(planner.startAttackTrail(2.0, 3, "lux", "melee", TEAM_COLOR.A, 0, 0, 1, 0, { x: 0.3, h: 1.5, y: -0.3 }), null);
  assert.equal(planner.startAttackTrail(2.0, 3, "lux", "ranged", TEAM_COLOR.A, 0, 0, 1, 0), null);
  assert.equal(planner.startCastTrail(2.0, 3, "lux", "target", TEAM_COLOR.A, 0, 0, 1, 0), null);
});
