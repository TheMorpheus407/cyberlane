import test from "node:test";
import assert from "node:assert/strict";
import { interruptingContact } from "../src/game/dashContact.ts";
import { contactIntegrity, meterLoss } from "../src/game/contactIntegrity.ts";
import { attachedPlate, clampUnitPlate, PlateSmoother, separateCombatPlates, type CombatPlate } from "../src/game/plateLayout.ts";
import { clearOfPanels, numberRise, placeNumber } from "../src/game/combatNumberLayout.ts";
import { CombatNumbers, type Receipt } from "../src/game/combatNumbersModel.ts";
import { maceContact } from "../src/game/maceContact.ts";
import * as THREE from "three";
import { markSelfSurface, occludedSelf } from "../src/game/selfSilhouette.ts";
import type { ScreenBounds } from "../src/game/hud/transientLayoutModel.ts";

test("the local rim reads occluded samples without replacing the fallen-body stencil", () => {
  const skin = new THREE.Mesh(new THREE.BufferGeometry(), new THREE.MeshBasicMaterial());
  const rim = new THREE.MeshBasicMaterial();
  markSelfSurface(skin, skin.material);
  occludedSelf(rim);
  assert.equal(skin.material.stencilWriteMask, 2);
  assert.equal(skin.material.stencilZPass, THREE.ReplaceStencilOp);
  assert.equal(rim.stencilFuncMask, skin.material.stencilWriteMask);
  assert.equal(rim.stencilRef, 0);
  assert.equal(rim.stencilWriteMask, 0);
  assert.equal(rim.depthFunc, THREE.GreaterDepth);
  assert.equal(rim.depthWrite, false);
});

test("two cannon contacts in one snapshot move the meter on their own frames", () => {
  const shot = { type: "damage", target: 1, attacker: 9, damageType: "kinetic", sourceKind: "structure", amount: 166.67 } as const;
  const events = [{ ...shot, tick: 12 }, { ...shot, amount: 42, tick: 14 }];
  const hp = (tick: number) => contactIntegrity(600, 391.4, 1, events, tick);
  assert.equal(hp(11.99), 600);
  assert.equal(Math.ceil(hp(12)), 434);
  assert.equal(meterLoss(hp(11.99), hp(12), shot.amount), 166);
  assert.equal(hp(13.99), hp(12));
  assert.equal(hp(14), 391.4);
  assert.equal(meterLoss(8, 0, 91), 91);
});

test("coincident plates clear the shop and the local plate in the same layout pass", () => {
  const boxes: ScreenBounds[] = [{ left: 1300, top: 0, right: 1600, bottom: 62 }];
  assert.equal(attachedPlate(1440, 41, 50, 30, 7, 900, 14, boxes, 1, true), null);
  assert.equal(attachedPlate(1440, 94, 50, 30, 7, 900, 14, boxes, 1, true), 0);
  assert.equal(attachedPlate(1440, 94, 50, 30, 7, 900, 6, boxes, 1, false), null);
  assert.equal(boxes.length, 2);
});

test("receipts drift from the first frame without jumping on grouped hits", () => {
  for (let i = 0; i < 46; i++) {
    const step = numberRise((i + 1) * 1000/60) - numberRise(i * 1000/60);
    assert.ok(step > 0 && step < 1);
  }
  const m = new CombatNumbers();
  const base: Receipt = { x: 2, y: 4, h: 1, target: 3, source: 1, priority: "ambient", amount: 140, kind: "basic", heavy: true };
  m.add(base, 0);
  assert.equal(m.labels.length, 0);
  m.add({ ...base, priority: "personal" }, 10);
  m.add({ ...base, priority: "personal" }, 90);
  assert.equal(m.labels[0].born, 10);
  m.add({ ...base, priority: "observed", kind: "program" }, 92);
  assert.ok(m.labels[0].rank > m.labels[1].rank);
});

test("the rotated striking face tracks the target across the pit", () => {
  for (const [x,y] of [[2.8,0],[0,-2.8],[-2.8,0]]) {
    const m = maceContact({ x: 0, y: 0 }, { x,y,radius: 0.5 }, 1.3);
    assert.ok(Math.hypot(m.x-x,m.y-y) < 0.51);
    assert.ok(Math.abs(m.x - (0.81*Math.cos(m.yaw)+2.60*Math.sin(m.yaw))*1.3 - m.stepX) < 1e-6);
  }
});

test("unit plates keep their anchor in crowds and move together at the viewport and Shop", () => {
  const hud = [{ left: 1290, top: 0, right: 1600, bottom: 64 }];
  const place = (x: number, y: number) => clampUnitPlate(x, y, 50, 24, 8, 1600, 900, hud);
  for (let i = 0; i < 8; i++) assert.equal(place(300, 250).y, 0);
  assert.ok(place(1599, 30).box.right <= 1600);
  assert.ok(place(1599, 30).box.top > 64);
});

test("three successive incoming hits keep their own lanes and normal lifetimes", () => {
  const m = new CombatNumbers();
  [117, 42, 15].forEach((amount, source) => m.add({ amount, source, target: 8, kind: "basic",
    heavy: amount > 90, priority: "danger", x: 2, y: 3, h: 1 }, source * 30));
  m.expire(779);
  assert.deepEqual(m.labels.map(l => [l.amount, l.slot]), [[117,0],[42,1],[15,2]]);
  m.expire(810);
  assert.deepEqual(m.labels.map(l => l.amount), [15]);
});

test("a late-tick projectile breaks the local channel on visible contact", () => {
  const make = (tick: number, presented: number, target = 1) => ({ tick: presented, ev: { type: "damage", tick,
    target, attacker: 2, damageType: "kinetic", sourceKind: "basicAttack", amount: 42 } as const });
  const impact = make(41, 44.5);
  const queue = [make(40, 40), make(41, 41, 2), impact, make(42, 46)];
  assert.equal(interruptingContact(queue, 1, 42), impact);
  assert.equal(interruptingContact(queue, 1, 45), undefined);
});

test("own and target plates share a bounded clearance before the Node is placed", () => {
  const make = (left: number, priority: number): CombatPlate =>
    ({ x: 0, y: 0, priority, box: { left, right: left+100, top: 100, bottom: 137 } });
  const local = make(600,3), target = make(635,2), node = make(630,0);
  const plates = new Map([[3,node],[2,target],[1,local]]);
  separateCombatPlates(plates,800,450,[],24);
  assert.ok(local.box.bottom < target.box.top || target.box.bottom < local.box.top);
  assert.ok(Math.abs(local.y) <= 24 && Math.abs(target.y) <= 24);
  for (const p of [local,target]) {
    const a=p.box,b=node.box;
    assert.ok(b.right <= a.left || a.right <= b.left || b.bottom <= a.top || a.bottom <= b.top);
  }
});

test("coincident receipts for the same program preserve the personal number in either order", () => {
  const hit: Receipt = { source: 1, target: 4, kind: "program", program: "spike", amount: 95.83, priority: "personal",
    heavy: true, x: 1, y: 2, h: 1 };
  for (const ownFirst of [true,false]) {
    const m=new CombatNumbers();
    const ally: Receipt = {...hit,source:2,priority:"observed"};
    m.add(ownFirst ? hit : ally,0);
    m.add(ownFirst ? ally : hit,310);
    m.add({...ally,target:5},330);
    assert.deepEqual(m.labels.map(l=>[l.priority,l.target,l.amount]),[["personal",4,95.83],["observed",5,95.83]]);
  }
});

test("damage numbers place above the target's bar and stay centred over crowded targets", () => {
  const body = { left: 444, right: 556, top: 262, bottom: 380 };
  const first = placeNumber(500, 300, 1, 24, [body], 1920, 1080);
  assert.ok(first && first.box.bottom <= body.top, "first number sits strictly above the bar");
  const second = placeNumber(500, 300, -1, 32, [body, first.box], 1920, 1080);
  assert.ok(second && second.box.bottom <= body.top, "stacked heavy number stays above the bar");
  assert.ok(Math.abs(second.x - 500) <= 50, "second number stacks vertically instead of drifting far sideways");
  // When an upper neighbour's bar blocks the immediate above-bar row, stack higher over the target's centre.
  const upperBar = { left: 444, right: 556, top: 224, bottom: 260 };
  const overCrowd = placeNumber(500, 300, -1, 34, [body, upperBar], 1920, 1080);
  assert.ok(overCrowd && overCrowd.x === 500 && overCrowd.box.bottom <= upperBar.top, "crowded number rises above upper bar over target centre");
});

test("a damage number never lies over a fixed HUD panel", () => {
  const scoreboard = { left: 512, right: 1088, top: 0, bottom: 106 };
  const actionBar = { left: 424, right: 1176, top: 780, bottom: 900 };
  assert.equal(clearOfPanels(800, 96, 24, 13, [scoreboard, actionBar], 900), 121, "below the scoreboard");
  assert.equal(clearOfPanels(800, 790, 24, 13, [scoreboard, actionBar], 900), 765, "above the action bar");
  assert.equal(clearOfPanels(300, 96, 24, 13, [scoreboard, actionBar], 900), 96, "beside a panel it stays where it is");
});

test("live 3v3 plates separate before overlap and Node bars clamp inside viewport margins without jumping", () => {
  const makeOp = (cx: number, cy: number, priority: number): CombatPlate =>
    ({ x: 0, y: 0, priority, box: { left: cx - 58, right: cx + 58, top: cy - 36, bottom: cy + 9 } });
  // Approaching neighbour inside leadX = 20 begins separating before horizontal boxes touch.
  const local = makeOp(500, 300, 3);
  const ally = makeOp(465, 315, 1);
  const foe = makeOp(625, 300, 1); // 9 px gap from local (inside leadX = 20)
  const plates = new Map([[1, local], [2, ally], [3, foe]]);
  const smoother = new PlateSmoother();
  separateCombatPlates(plates, 1920, 1080, [], 24, { leadX: 20, operativeLimit: 78, structureMargin: 14, sides: smoother.sides });
  assert.notEqual(foe.y, 0, "approaching operative starts separating before horizontal overlap");

  // Once overlapping in a 3-way scrum, local and priority-1 foe separate cleanly with zero overlap.
  const local2 = makeOp(500, 300, 3);
  const ally2 = makeOp(470, 312, 1);
  const foe2 = makeOp(545, 300, 1);
  const scrum = new Map([[1, local2], [2, ally2], [3, foe2]]);
  separateCombatPlates(scrum, 1920, 1080, [], 24, { leadX: 20, operativeLimit: 78, structureMargin: 14, sides: smoother.sides });
  assert.ok(local2.box.bottom <= foe2.box.top || foe2.box.bottom <= local2.box.top, "3v3 priority-1 plate clears local bar");

  // Node bar at the right edge stays strictly inside [14, width - 14] and avoids operatives above without flipping.
  const nodeSmoother = new PlateSmoother();
  let prevNodeY: number | null = null;
  for (let step = 0; step < 30; step++) {
    const tankY = 170 + step * 2;
    const tank = makeOp(1840, tankY, 1);
    const node: CombatPlate = { x: 0, y: 0, priority: 0, box: { left: 1850, right: 1960, top: 175, bottom: 195 } };
    const m = new Map([[10, tank], [1_000_001, node]]);
    separateCombatPlates(m, 1920, 1080, [], 24, { leadX: 20, operativeLimit: 60, structureMargin: 14, sides: nodeSmoother.sides });
    nodeSmoother.apply(m, 1 / 60, 1920, 1080, 14);
    assert.ok(node.box.right <= 1920 - 14 + 1e-6, `Node right edge inside margin: ${node.box.right}`);
    if (prevNodeY !== null) assert.ok(Math.abs(node.box.top - prevNodeY) < 12, `no vertical teleport: ${prevNodeY} -> ${node.box.top}`);
    prevNodeY = node.box.top;
  }
});
