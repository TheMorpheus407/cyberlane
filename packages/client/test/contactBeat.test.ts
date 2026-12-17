import test from "node:test";
import assert from "node:assert/strict";
import { contactBeat, fallDirection } from "../src/game/contactBeat.ts";
import { ContactViews } from "../src/game/contactViews.ts";
import { lineHandoff } from "../src/game/lineHandoff.ts";
import { clearHeader } from "../src/game/hud/noticeClearance.ts";
import { MoveGuideModel } from "../src/game/guide/moveGuideModel.ts";
import { UnitAnimator } from "../src/game/unitAnim.ts";
import table from "../../../art/models/units_table.json" with { type: "json" };

test("heavy light decays monotonically while the body recovers", () => {
  assert.equal(contactBeat(0,false).light, 1);
  for (let frame = 1; frame <= 20; frame++) {
    assert.ok(contactBeat(frame/60,true).light <= contactBeat((frame-1)/60,true).light);
  }
  assert.ok(contactBeat(0.19,true).bend > 0.4);
  assert.equal(contactBeat(0.30,true).bend, 0);
  assert.equal(contactBeat(0.095,false).bend, 0);
});

test("structure notices wait for render contact, expire within 220 ms and appear once", () => {
  const buffer = new ContactViews<{tick:number}>();
  const seen: number[] = [];
  const show = (v:{tick:number}) => seen.push(v.tick);
  buffer.push({tick:3},0); buffer.advance(3,0,show);
  buffer.push({tick:7},100,6); buffer.push({tick:9},200);
  buffer.advance(5.9,210,show); assert.deepEqual(seen,[3]);
  buffer.advance(6,215,show); assert.deepEqual(seen,[3,7]);
  buffer.advance(6,420,show); buffer.advance(12,450,show);
  assert.deepEqual(seen,[3,7,9]);
});

test("the baked forward fall takes the direction away from the nearest Operative", () => {
  assert.equal(fallDirection(4,2,[{x:3,y:2},{x:7,y:2}],0),Math.PI/2);
  assert.equal(fallDirection(4,2,[],1),1);
});

test("the mace waits on approach until the damage marker, then plays its recovery", () => {
  const anim = new UnitAnimator(table.wrecker_mech,0);
  anim.prepareSlam(1);
  const sweep = [1.16,1.18,1.20,1.22].map(t => anim.update(t,0).time);
  assert.ok(sweep.every(time => time <= table.wrecker_mech.clips.attack.hit - 0.09));
  const frames = [1.18,1.20,1.22,1.235].map(t => {
    anim.approachSlam(t,1.24-t);
    return anim.update(t,0).time;
  });
  assert.ok(frames.every((time,i) => time < table.wrecker_mech.clips.attack.hit && (i===0 || time > frames[i-1])));
  anim.landSlam(1.24);
  assert.ok(Math.abs(anim.update(1.24,0).time - table.wrecker_mech.clips.attack.hit) < 1e-6);
  assert.ok(anim.update(1.34,0).time > table.wrecker_mech.clips.attack.hit);
});

test("world plates clear the whole active header and retain open positions", () => {
  const rect={left:400,top:0,right:900,bottom:124};
  assert.equal(clearHeader(410,95,40,28,rect),158);
  assert.equal(clearHeader(290,95,40,28,rect),95);
  assert.equal(clearHeader(600,-5,40,28,rect),-5);
});

test("movement in a script or attack-move route clears onboarding and a teleport alone does not", () => {
  const guide=new MoveGuideModel();
  const from={x:10,y:20,alive:true};
  const walking={...from,x:10.4,order:"move" as const,route:[14,20],attackMove:null};
  assert.ok(guide.walked(from,walking));
  assert.equal(guide.walked(from,{...walking,x:40}),false);
});

test("the line covers only the gap between release and the first in-flight view", () => {
  assert.equal(lineHandoff(788.9,789,3,false), false);
  assert.equal(lineHandoff(789,789,3,false), true);
  assert.equal(lineHandoff(791.7,789,3,false), true);
  assert.equal(lineHandoff(791,789,3,true), false);
  assert.equal(lineHandoff(792,789,3,false), false);
});

test("Wrecker swings advance continuously through wind-up, approach, contact and Swing 2 cross-fade", () => {
  const anim = new UnitAnimator(table.wrecker_mech, 0);
  const hit = table.wrecker_mech.clips.attack.hit;
  // Swing 1: prepare 250 ms before contact, approach over final 100 ms, land at t = 1.25.
  anim.update(0.98, 0);
  anim.prepareSlam(1.0, 0.25);
  let prevTime = anim.update(1.0, 0).time;
  for (let i = 1; i <= 15; i++) {
    const t = 1.0 + i / 60;
    const rem = 1.25 - t;
    if (rem > 0 && rem <= 0.1) anim.approachSlam(t, rem);
    else if (rem <= 0) anim.landSlam(t, 1.0);
    const pose = anim.update(t, 0);
    assert.equal(pose.clip, "attack");
    assert.ok(pose.time >= prevTime - 1e-6, `monotonic step at frame ${i}: ${prevTime} -> ${pose.time}`);
    assert.ok(pose.time - prevTime <= 0.035, `no single-frame jump at frame ${i}: ${prevTime} -> ${pose.time}`);
    prevTime = pose.time;
  }
  assert.ok(Math.abs(prevTime - hit) < 0.02);
  // Swing 2 (1.0 s later): anticipated wind-up blends explicitly out of Swing 1's recovery.
  let blended = false;
  let lastT = prevTime;
  for (let i = 1; i <= 60; i++) {
    const t = 1.25 + i / 60;
    const rem = 2.25 - t;
    if (rem > 0 && rem <= 0.1) anim.approachSlam(t, rem);
    else if (rem <= 0) anim.landSlam(t, 1.0);
    const pose = anim.update(t, 0);
    if (pose.from === "attack" && pose.mix < 1) blended = true;
    if (rem > 0 && rem <= 0.45) {
      assert.ok(pose.time >= lastT - 1e-6 && pose.time - lastT <= 0.05, `swing 2 smooth at rem=${rem.toFixed(3)}: ${lastT} -> ${pose.time}`);
    }
    lastT = pose.time;
  }
  assert.ok(blended, "Swing 2 wind-up must cross-fade out of Swing 1 recovery");
  assert.ok(Math.abs(lastT - hit) < 1e-5);
});
