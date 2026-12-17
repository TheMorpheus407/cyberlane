import assert from "node:assert/strict";
import { test } from "node:test";
import table from "../../../art/models/operatives/operatives_table.json" with { type: "json" };
import { ClipDirector, type ClipTable, type FigureState } from "../src/game/figureAnim.ts";
import {
  basicAttackTravelTicks,
  LUX_MELEE_HIT_MARKER,
  SUDO_MELEE_SNAP_MARKER,
  sudoPrepRenderTick,
  sudoTargetRenderTick,
} from "../src/game/sudoAttackSync.ts";
import { AttackFlights } from "../src/game/vfxAttackFlight.ts";

const CLIP_TABLE = table.clips as unknown as ClipTable;
const STAND: FigureState = { alive: true, speed: 0, stunned: false, channel: null, victory: false };

test("basicAttackTravelTicks matches server moveProjectiles step count", () => {
  assert.equal(basicAttackTravelTicks(1.35, 0.5, 25, 30), 2);
  assert.equal(basicAttackTravelTicks(1.0, 0.5, 25, 30), 1);
  assert.equal(basicAttackTravelTicks(5.08, 0.5, 25, 30), 6);
  assert.equal(basicAttackTravelTicks(5.52, 0.5, 25, 30), 7);
});

test("sudoTargetRenderTick aligns melee strikes to hitTick and ranged releases to launchTick", () => {
  // Melee Hit 1: fresh command waits for window boundary + travel ticks, then locks to server hitTick.
  assert.equal(
    sudoTargetRenderTick({ melee: true, firedTick: 348.36, launchTick: null, hitTick: null, autoRepeat: false, windowTicks: 3, travelTicks: 2 }),
    353,
  );
  assert.equal(
    sudoTargetRenderTick({ melee: true, firedTick: 348.36, launchTick: 351, hitTick: 353, autoRepeat: false, windowTicks: 3, travelTicks: 2 }),
    353,
  );
  // Melee Hits 2..3 (auto-repeat): readyTick + travelTicks, matching authoritative hitTick.
  assert.equal(
    sudoTargetRenderTick({ melee: true, firedTick: 381.36, launchTick: null, hitTick: null, autoRepeat: true, windowTicks: 3, travelTicks: 2 }),
    383,
  );
  assert.equal(sudoPrepRenderTick(381, true, 2), 383);

  // Ranged Hit 1 & Hits 2..6: release lands on launchTick in render-clock time (resisting readyTick frame drift).
  assert.equal(
    sudoTargetRenderTick({ melee: false, firedTick: 141.85, launchTick: null, hitTick: null, autoRepeat: false, windowTicks: 3, travelTicks: 6 }),
    144,
  );
  assert.equal(
    sudoTargetRenderTick({ melee: false, firedTick: 174.01, launchTick: null, hitTick: null, autoRepeat: true, windowTicks: 3, travelTicks: 6 }),
    174,
  );
  assert.equal(
    sudoTargetRenderTick({ melee: false, firedTick: 301.82, launchTick: null, hitTick: null, autoRepeat: true, windowTicks: 3, travelTicks: 7, serverReadyTick: 300 }),
    300,
  );
  assert.equal(
    sudoTargetRenderTick({ melee: false, firedTick: 174.01, launchTick: 174, hitTick: 180, autoRepeat: true, windowTicks: 3, travelTicks: 6 }),
    174,
  );
  assert.equal(sudoPrepRenderTick(174, false, 6), 174);
});

test("ClipDirector retimes SUDO melee wind-up continuously onto 0.20 s snap marker without cross-fade restart", () => {
  const d = new ClipDirector(CLIP_TABLE, {
    runSpeed: table.figures.sudo.runSpeed,
    attackVariants: { attack_melee: ["attack_melee", "attack_melee_2"] },
    attackMarkers: { attack_melee: SUDO_MELEE_SNAP_MARKER },
    attackDurations: { attack_melee: 0.7, attack_melee_2: 0.7 },
  });
  d.update(0, STAND);
  d.update(0.5, STAND);

  // Start a 0.20 s melee wind-up aiming for t = 0.70 s.
  d.retimePrepAttack(0.5, "attack_melee", 0.2);
  assert.ok(Math.abs((d.preparedAttackMarker ?? 0) - 0.7) < 1e-6);

  let prevTime = -1;
  // Advance 5 frames, then shift target strike 1 tick (+0.033 s) later (as when server confirms 1 tick later).
  for (let i = 1; i <= 5; i++) {
    const t = 0.5 + i / 60;
    d.retimePrepAttack(t, "attack_melee", 0.7 - t);
    const layers = d.update(t, STAND);
    const melee = layers.find((l) => l.clip === "attack_melee");
    assert.ok(melee && melee.time >= prevTime - 1e-6, `monotonic at frame ${i}`);
    prevTime = melee.time;
  }

  // Shift target strike to 0.733 s; clip time stays monotonic and does not spawn a duplicate melee track.
  for (let i = 6; i <= 14; i++) {
    const t = 0.5 + i / 60;
    const rem = 0.733 - t;
    if (rem > 0.002) d.retimePrepAttack(t, "attack_melee", rem);
    const layers = d.update(t, STAND);
    const meleeLayers = layers.filter((l) => l.clip === "attack_melee");
    assert.equal(meleeLayers.length, 1, "retiming must keep a single track without restarting cross-fades");
    assert.ok(meleeLayers[0].time >= prevTime - 1e-6, `monotonic after retime at frame ${i}`);
    assert.ok(meleeLayers[0].time <= SUDO_MELEE_SNAP_MARKER + 1e-5, "prepped wind-up never spills past snap marker");
    prevTime = meleeLayers[0].time;
  }

  // Release at t = 0.733 s lands squarely on the 0.20 s physical snap peak and finishes at 0.70 s duration.
  d.attack(0.733, "attack_melee", true);
  const strike = d.update(0.733, STAND).find((l) => l.clip === "attack_melee");
  assert.ok(strike && Math.abs(strike.time - SUDO_MELEE_SNAP_MARKER) < 1e-4, `strike clipTime=${strike?.time}`);
  assert.equal(d.preparedAttackMarker, null);

  // Follow-through finishes after 0.50 s (0.70 - 0.20), returning to idle by t = 1.25 s.
  for (let t = 0.75; t <= 1.26; t += 1 / 60) d.update(t, STAND);
  assert.equal(d.chosen, "idle");

  // Cancelling a prepped wind-up clears it cleanly without advancing combo or playing recovery.
  d.retimePrepAttack(1.5, "attack_melee", 0.18);
  d.update(1.52, STAND);
  assert.equal(d.chosen, "attack_melee");
  d.cancelPrepAttack();
  d.update(1.54, STAND);
  assert.equal(d.chosen, "idle");
});

test("syncedArrival flight moves linearly across server travel ticks and arrives on the final frame before hitTick", () => {
  const attacker = { x: 0, y: 0, mode: "attack", target: 11, range: 6 };
  const target = { x: 5.08, y: 0, radius: 0.5, height: 1.15 };
  const shots = new AttackFlights(25, 3, 30);

  // Predicted flight created at est = 141.5 (render = 137.0), held awaitingMuzzle until render = 144.0 (launchTick).
  assert.equal(shots.update(0, 141.5, attacker, () => target, true, 137.0), true);
  const flight = shots.shots[0];
  flight.syncedArrival = true;
  flight.awaitingMuzzle = true;
  flight.estimateHit = 150;

  let released = false;
  let distTwoFramesBefore = 0;
  let distOneFrameBefore = 0;
  for (let f = 1; f <= 30; f++) {
    const now = f * (1000 / 60);
    const est = 141.5 + f * 0.5;
    const render = est - 4.5;
    if (est === 145.0) shots.confirm(11, 144);
    if (est === 151.0) shots.scheduleHit(11, 150);
    shots.update(now, est, attacker, () => target, true, render);
    if (!released && render >= 144.0) {
      flight.awaitingMuzzle = false;
      flight.x = 1.4;
      flight.y = 0;
      flight.h = 1.25;
      released = true;
    }
    if (render === 149.0) distTwoFramesBefore = Math.hypot(target.x - flight.x, target.y - flight.y);
    if (render === 149.5) distOneFrameBefore = Math.hypot(target.x - flight.x, target.y - flight.y);
    if (render === 150.0) assert.equal(shots.shots.length, 0, "flight removed on exact hitTick");
  }
  // Two frames (-33 ms) before impact the bolt tip (+0.12 synced lead) is clearly outside target edge (r = 0.50).
  assert.ok(distTwoFramesBefore - 0.12 > target.radius + 0.1, `2 frames before: tip dist=${distTwoFramesBefore - 0.12}`);
  // One frame (-16.7 ms) before impact the bolt tip arrives right at the target silhouette.
  assert.ok(distOneFrameBefore - 0.12 <= target.radius + 0.1, `1 frame before: tip dist=${distOneFrameBefore - 0.12}`);
});

test("ClipDirector retimes LUX melee wind-up continuously onto 0.22 s hit marker", () => {
  const d = new ClipDirector(CLIP_TABLE, {
    runSpeed: table.figures.lux.runSpeed,
    attackVariants: { attack_melee: ["attack_melee", "attack_melee_2"] },
    attackMarkers: { attack_melee: LUX_MELEE_HIT_MARKER },
    attackDurations: { attack_melee: 0.9, attack_melee_2: 0.9 },
  });
  d.update(0, STAND);
  d.update(0.5, STAND);
  d.retimePrepAttack(0.5, "attack_melee", 0.22);
  let prev = -1;
  for (let i = 1; i <= 12; i++) {
    const t = 0.5 + i / 60;
    const rem = 0.72 - t;
    if (rem > 0.002) d.retimePrepAttack(t, "attack_melee", rem);
    const l = d.update(t, STAND).find((x) => x.clip === "attack_melee");
    assert.ok(l && l.time >= prev - 1e-6 && l.time <= LUX_MELEE_HIT_MARKER + 1e-5);
    prev = l.time;
  }
  d.attack(0.72, "attack_melee", true);
  const hit = d.update(0.72, STAND).find((x) => x.clip === "attack_melee");
  assert.ok(hit && Math.abs(hit.time - LUX_MELEE_HIT_MARKER) < 1e-4, `lux strike clipTime=${hit?.time}`);
});
