import assert from "node:assert/strict";
import { test } from "node:test";
import table from "../../../art/models/operatives/operatives_table.json" with { type: "json" };
import { basicAttackSyncFor, hidesMeleeBolt, prepTrailFor } from "../src/game/basicAttackSync.ts";
import {
  ClipDirector,
  HALO_DASH_ANTICIPATION,
  OMA_DASH_ANTICIPATION,
  type ClipTable,
  type FigureState,
} from "../src/game/figureAnim.ts";

const CLIP_TABLE = table.clips as unknown as ClipTable;
const STAND: FigureState = { alive: true, speed: 0, stunned: false, channel: null, victory: false };

test("basicAttackSyncFor returns exact per-figure sync profiles and leaves other figures on the default path", () => {
  const sudo = basicAttackSyncFor("sudo");
  assert.ok(sudo);
  assert.equal(sudo.syncRanged, true);
  assert.equal(sudo.syncMelee, true);
  assert.equal(sudo.syncedArrival, true);
  assert.deepEqual(sudo.prepTrail, {
    lead: 0.085,
    meleeOnly: false,
    seedBone: null,
    maxSampleHeight: 1.46,
    minReleaseRadius: 0.46,
    freezeAgeFraction: 0.28,
  });
  assert.ok(prepTrailFor(sudo, true));
  assert.ok(prepTrailFor(sudo, false));
  assert.equal(sudo.attackMarkers?.attack_melee, 0.2);

  const halo = basicAttackSyncFor("halo");
  assert.ok(halo);
  assert.equal(halo.syncRanged, true);
  assert.equal(halo.syncMelee, true);
  assert.equal(halo.syncedArrival, true);
  assert.equal(halo.prepTrail?.seedBone, "socket_hand_r");
  assert.ok(prepTrailFor(halo, true));
  assert.ok(prepTrailFor(halo, false));
  assert.equal(halo.fallbackViewTarget, true);
  // Each wind-up shows his whole clip: the lead is the marker itself.
  assert.equal(halo.windupLeadRanged, halo.attackMarkers?.attack_ranged);
  assert.equal(halo.windupLeadMelee, halo.attackMarkers?.attack_melee);
  assert.equal(halo.useGlbAttackDurations, true);

  const oma = basicAttackSyncFor("oma");
  assert.ok(oma);
  assert.equal(oma.syncRanged, true);
  assert.equal(oma.syncMelee, true);
  assert.equal(oma.syncedArrival, true);
  assert.equal(oma.windupLeadMelee, 0.22);
  assert.equal(oma.prepTrail, null);
  assert.equal(oma.attackMarkers?.attack_melee, 0.22);
  assert.equal(oma.attackMarkers?.attack_ranged, 0.2);

  const hush = basicAttackSyncFor("hush");
  assert.ok(hush);
  assert.equal(hush.syncRanged, true);
  assert.equal(hush.syncMelee, true);
  assert.equal(hush.syncedArrival, true);
  assert.equal(hush.windupLeadRanged, hush.attackMarkers?.attack_ranged);
  assert.equal(hush.windupLeadMelee, hush.attackMarkers?.attack_melee);
  assert.equal(hush.useGlbAttackDurations, true);
  assert.equal(hush.fallbackViewTarget, false);
  assert.deepEqual(hush.prepTrail, {
    lead: 0.1,
    meleeOnly: false,
    seedBone: "socket_hand_r",
    maxSampleHeight: null,
    minReleaseRadius: 0,
    freezeAgeFraction: null,
  });
  assert.ok(prepTrailFor(hush, true));
  assert.ok(prepTrailFor(hush, false));

  const lux = basicAttackSyncFor("lux");
  assert.ok(lux);
  assert.equal(lux.syncRanged, true);
  assert.equal(lux.syncMelee, true);
  assert.equal(lux.syncedArrival, true);
  assert.equal(lux.windupLeadRanged, 0.2);
  assert.equal(lux.windupLeadMelee, 0.22);
  assert.equal(lux.fallbackViewTarget, true);
  assert.deepEqual(lux.prepTrail, {
    lead: 0.105,
    meleeOnly: true,
    seedBone: "socket_hand_r",
    maxSampleHeight: 1.85,
    minReleaseRadius: 0,
    freezeAgeFraction: null,
  });
  assert.ok(prepTrailFor(lux, true));
  assert.equal(prepTrailFor(lux, false), null);
  assert.equal(lux.attackMarkers?.attack_melee, 0.22);
  assert.equal(lux.useGlbAttackDurations, true);

  const volty = basicAttackSyncFor("volty");
  assert.ok(volty);
  assert.equal(volty.syncRanged, true);
  assert.equal(volty.syncMelee, true);
  assert.equal(volty.syncedArrival, true);
  assert.equal(volty.prepTrail, null);
  assert.equal(volty.attackMarkers?.attack_ranged, 0.24);
  assert.equal(volty.attackMarkers?.attack_melee, 0.26);
  assert.equal(volty.useGlbAttackDurations, true);

  const mvp = basicAttackSyncFor("mvp");
  assert.ok(mvp);
  assert.equal(mvp.syncRanged && mvp.syncMelee && mvp.syncedArrival, true);
  assert.equal(mvp.prepTrail, null);
  assert.deepEqual(mvp.attackMarkers, { attack_melee: 0.25, attack_ranged: 0.2 });
  assert.equal(mvp.useGlbAttackDurations, true);

  assert.equal(basicAttackSyncFor(null), null);

  assert.equal(hidesMeleeBolt("volty"), true);
  assert.equal(hidesMeleeBolt("sudo"), true);
  assert.equal(hidesMeleeBolt("halo"), true);
  assert.equal(hidesMeleeBolt("oma"), true);
  assert.equal(hidesMeleeBolt("hush"), true);
  assert.equal(hidesMeleeBolt("lux"), true);
  assert.equal(hidesMeleeBolt("mvp"), true);
  assert.equal(hidesMeleeBolt("opal"), true);

  const opal = basicAttackSyncFor("opal");
  assert.ok(opal);
  assert.equal(opal.syncRanged && opal.syncMelee && opal.syncedArrival, true);
  // Both wind-ups fit the director's prep window, so a prepared attack always shows its rise.
  assert.ok(opal.windupLeadRanged <= 0.22 && opal.windupLeadMelee <= 0.22);
  assert.equal(opal.useGlbAttackDurations, true);
});

test("unified dash anticipation serves HALO creep-coil and OMA retimeDash leap-hold without altering default figures", () => {
  // HALO preset: coils 0..go across wind-up, creeps up to go+0.06 past launchAt, continues smoothly on fast travel.
  const halo = new ClipDirector(CLIP_TABLE, { runSpeed: table.figures.halo.runSpeed, dashAnticipate: HALO_DASH_ANTICIPATION });
  halo.update(0, STAND);
  halo.update(0.5, STAND);
  halo.dash(0.65);
  const atLaunch = halo.update(0.65, STAND).find((l) => l.clip === "dash");
  assert.ok(atLaunch && Math.abs(atLaunch.time - 0.06) < 1e-4, `HALO coil at launchAt: ${atLaunch?.time}`);
  const afterDelay = halo.update(0.85, STAND).find((l) => l.clip === "dash");
  assert.ok(afterDelay && afterDelay.time > 0.09 && afterDelay.time <= 0.1201, `HALO creep past launchAt: ${afterDelay?.time}`);
  // Timeout while standing transitions into recovery, then returns to idle.
  halo.update(1.12, STAND);
  for (let t = 1.15; t <= 1.6; t += 1 / 60) halo.update(t, STAND);
  assert.equal(halo.chosen, "idle");

  // OMA preset: holds strictly at <= go until launch, guarantees go..land stride even when speed drops mid-glide, and cancels directly on timeout.
  const oma = new ClipDirector(CLIP_TABLE, { runSpeed: table.figures.oma.runSpeed, dashAnticipate: OMA_DASH_ANTICIPATION });
  oma.update(0, STAND);
  oma.update(1.0, STAND);
  oma.retimeDash(1.0, 0.2);
  const beforeGo = oma.update(1.25, STAND).find((l) => l.clip === "dash");
  assert.ok(beforeGo && Math.abs(beforeGo.time - 0.06) < 1e-4, `OMA holds at go: ${beforeGo?.time}`);
  // Timeout cancels cleanly back to idle.
  oma.update(1.45, STAND);
  assert.equal(oma.chosen, "idle");
  // Uplink arrival clears any active anticipation.
  oma.retimeDash(2.0, 0.2);
  oma.update(2.05, STAND);
  assert.equal(oma.chosen, "dash");
  oma.uplinkArrive(2.06);
  oma.update(2.07, STAND);
  assert.equal(oma.chosen, "uplink_arrive");
});
