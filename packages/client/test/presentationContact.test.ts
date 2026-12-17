import assert from "node:assert/strict";
import test from "node:test";
import * as THREE from "three";
import { BUILDS } from "@cyberlane/botclient";
import type { BalanceData } from "@cyberlane/sim";
import balance from "../../../content/balance.json" with { type: "json" };
import { ProgramBook } from "../src/programs/model.ts";
import { BodyContact } from "../src/game/bodyContact.ts";
import { directStrike, dashTravel, pendingDamage, waitForDashContact } from "../src/game/dashContact.ts";
import { healAttribution, hitScale } from "../src/game/hitFeedbackModel.ts";
import { attachedPlate } from "../src/game/plateLayout.ts";
import { markSelfSurface, occludedSelf } from "../src/game/selfSilhouette.ts";

test("a crowded secondary plate yields at its anchor, and a primary can never cover Shop", () => {
  const shop = { left: 68, right: 119, top: 3, bottom: 42 };
  const crowd = { left: 71, right: 114, top: 44, bottom: 191 };
  assert.equal(attachedPlate(92, 100, 22, 12, 6, 250, 6, [shop,crowd], 1, false), null);
  assert.equal(attachedPlate(92, 100, 22, 12, 6, 250, 14, [shop,crowd], 1, true), 0);
  assert.equal(attachedPlate(92, 20, 22, 12, 6, 250, 24, [shop], 1, true), null);
  assert.equal(attachedPlate(92, 50, 22, 12, 6, 250, 14, [shop], 1, true), 6);
});

test("the occluded hull excludes every marked body pixel, including hidden surfaces", () => {
  const body = new THREE.Mesh(new THREE.BufferGeometry(), new THREE.MeshBasicMaterial());
  const rim = new THREE.MeshBasicMaterial();
  markSelfSurface(body, body.material);
  occludedSelf(rim);
  assert.equal(body.material.stencilZFail, THREE.ReplaceStencilOp);
  assert.equal(body.material.stencilZPass, THREE.ReplaceStencilOp);
  assert.equal(rim.stencilFuncMask, body.material.stencilWriteMask);
  assert.equal(rim.stencilRef, 0);
  assert.equal(rim.side, THREE.BackSide);
  assert.equal(rim.depthFunc, THREE.GreaterDepth);
});

test("a small confirmed critical holds the contact pose only for personal and incoming damage", () => {
  const impact = hitScale(15, 600, "personal", false, true);
  assert.ok(impact.heavy);
  assert.equal(hitScale(15, 600, "personal", false).heavy, false);
  assert.equal(hitScale(15, 600, "ambient", false, true).hold, 0);
  assert.equal(hitScale(15, 600, "personal", true, true).hold, 0);
  const body = new BodyContact();
  body.strike(1, impact, 1, 0);
  assert.equal(body.holdPose(1), false);
  assert.equal(body.holdPose(1.016), true);
  assert.equal(body.holdPose(1.049), true);
  assert.equal(body.holdPose(1.051), false);
});

test("Lunge restores early damage on the meter until the dash has reached the target edge", () => {
  const book = new ProgramBook(balance as BalanceData);
  const opening = BUILDS.assassin.opening.find(item => "program" in item && item.program.id === "lunge");
  assert.ok(opening && "program" in opening);
  const spike = BUILDS.burst.opening.find(item => "program" in item && item.program.id === "spike");
  assert.ok(spike && "program" in spike);
  assert.equal(directStrike(book.info(spike.program)), true);
  assert.equal(directStrike(book.info(opening.program)), false);
  const local = { x: 12, y: 8, radius: 0.5 };
  assert.equal(dashTravel(book.info(opening.program), local, { ...local, x: 17 }), 0.1);
  assert.equal(dashTravel(book.info(opening.program), local, local), 0);
  assert.equal(dashTravel(book.uplink, local, { ...local, x: 17 }), 0);
  const ev = { type: "damage", target: 1, attacker: 2, tick: 18, amount: 40, sourceKind: "program", damageType: "kinetic", program: "lunge" } as const;
  const queue = [{ tick: 21, ev }];
  assert.equal(pendingDamage(queue, 1, 17), 0);
  assert.equal(pendingDamage(queue, 1, 20.99), 40);
  assert.equal(pendingDamage(queue, 2, 20.99), 0);
  assert.equal(pendingDamage(queue, 1, 21), 0);
  const dash = { tick: 21, dashDeadline: 24, ev };
  const ordinary = { tick: 21, ev: { ...ev, program: "other" } };
  const ordered = [dash, ordinary];
  const bodies = new Map([[1, local], [2, { ...local, x: 14 }]]);
  waitForDashContact(ordered, 21, bodies);
  assert.equal(ordered[0], ordinary);
  assert.equal(dash.tick, 21.25);
  bodies.set(2, { ...local, x: 13 });
  waitForDashContact(ordered, 21.25, bodies);
  assert.equal(dash.tick, 21.25);
});

test("heals keep visible sources separate and never infer a hidden healer", () => {
  assert.deepEqual(healAttribution(1,4,1), {source:1,priority:"personal"});
  assert.deepEqual(healAttribution(1,4,2), {source:2,priority:"observed"});
  assert.deepEqual(healAttribution(1,4), {source:null,priority:"observed"});
  assert.deepEqual(healAttribution(1,1), {source:null,priority:"personal"});
});
