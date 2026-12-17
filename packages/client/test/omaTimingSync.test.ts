import assert from "node:assert/strict";
import { test } from "node:test";
import catalogue from "../../../content/catalogue.json" with { type: "json" };
import balance from "../../../content/balance.json" with { type: "json" };
import table from "../../../art/models/operatives/operatives_table.json" with { type: "json" };
import { CastPredictor } from "../src/game/castPredict.ts";
import { ClipDirector, type ClipTable, type FigureState } from "../src/game/figureAnim.ts";
import type { HoloShape, HoloStyle } from "../src/game/holograms.ts";
import {
  OMA_MELEE_HIT_MARKER,
  OMA_RANGED_FIRE_MARKER,
  omaCastTargetRenderTick,
  omaDashLaunchRenderTick,
  omaIsRenderSyncedCast,
} from "../src/game/omaTimingSync.ts";
import { ProgramBook } from "../src/programs/model.ts";
import type { BalanceData, ProgramDef } from "@cyberlane/sim";

const CLIP_TABLE = table.clips as unknown as ClipTable;
const STAND: FigureState = { alive: true, speed: 0, stunned: false, channel: null, victory: false };

test("omaIsRenderSyncedCast selects OMA non-projectile casts and excludes skillshots and dashes", () => {
  assert.equal(omaIsRenderSyncedCast("circle", false), true);
  assert.equal(omaIsRenderSyncedCast("cone", false), true);
  assert.equal(omaIsRenderSyncedCast("target", true), true);
  assert.equal(omaIsRenderSyncedCast("self", false), true);
  assert.equal(omaIsRenderSyncedCast("nova", false), true);
  assert.equal(omaIsRenderSyncedCast("line", false), false);
  assert.equal(omaIsRenderSyncedCast("move", false), false);
});

test("omaCastTargetRenderTick and omaDashLaunchRenderTick lock onto ack and damage ticks", () => {
  // Before ack: ceil(sentEstTick / windowTicks) * windowTicks + windupTicks + 1 (server effect tick after wind-up).
  assert.equal(
    omaCastTargetRenderTick({ sentEstTick: 301.2, appliesTick: null, damageTick: null, windupTicks: 5, windowTicks: 3 }),
    309,
  );
  // After ack (applies = 306): 306 + 5 + 1 = 312.
  assert.equal(
    omaCastTargetRenderTick({ sentEstTick: 301.2, appliesTick: 306, damageTick: null, windupTicks: 5, windowTicks: 3 }),
    312,
  );
  // After damage event arrives (still ~150 ms before renderTick): locks to exact damageTick.
  assert.equal(
    omaCastTargetRenderTick({ sentEstTick: 301.2, appliesTick: 306, damageTick: 313, windupTicks: 5, windowTicks: 3 }),
    313,
  );
  // Dash launch tick tracks appliesTick + windupTicks.
  assert.equal(omaDashLaunchRenderTick(711.4, null, 5, 3), 719);
  assert.equal(omaDashLaunchRenderTick(711.4, 717, 5, 3), 722);
});

test("ClipDirector.retimeCast smoothly advances cast_point onto 0.34 s stamp without restarting cross-fade", () => {
  const d = new ClipDirector(CLIP_TABLE, {
    runSpeed: table.figures.oma.runSpeed,
    attackVariants: { attack_melee: ["attack_melee", "attack_melee_2"] },
    attackMarkers: { attack_melee: OMA_MELEE_HIT_MARKER, attack_ranged: OMA_RANGED_FIRE_MARKER },
    attackDurations: { attack_melee: 0.85, attack_melee_2: 0.85 },
  });
  d.update(0, STAND);
  d.update(1.0, STAND);

  // Start E (cast_point, mark = 0.34 s) aiming 0.40 s ahead (t = 1.40 s).
  d.retimeCast(1.0, "cast_point", 0.40, true);
  let prev = -1;
  for (let i = 1; i <= 24; i++) {
    const t = 1.0 + i / 60;
    // Halfway through, server damage tick shifts target by +0.033 s to 1.433 s.
    const target = i < 12 ? 1.40 : 1.433;
    const rem = Math.max(0, target - t);
    d.retimeCast(t, "cast_point", rem, true);
    const layers = d.update(t, STAND);
    const castLayers = layers.filter((l) => l.clip === "cast_point");
    assert.equal(castLayers.length, 1, `single track without cross-fade restart at frame ${i}`);
    assert.ok(castLayers[0].time >= prev - 1e-6, `monotonic clip time at frame ${i}`);
    prev = castLayers[0].time;
  }
  // Exact release at t = 1.433 s lands squarely on cast marker (0.34 s).
  d.retimeCast(1.433, "cast_point", 0, true);
  const stamp = d.update(1.433, STAND).find((l) => l.clip === "cast_point");
  assert.ok(stamp && Math.abs(stamp.time - 0.34) < 1e-4, `stamp time=${stamp?.time}`);
});

test("ClipDirector.retimeDash holds crouch-coil across wind-up, completes leaping stride, and yields to cast_self", () => {
  const d = new ClipDirector(CLIP_TABLE, { runSpeed: table.figures.oma.runSpeed });
  d.update(0, STAND);
  d.update(2.0, STAND);

  // Start dash wind-up 0.25 s before launch: must stay in `dash` crouch-coil (0 -> 0.06), never revert to idle.
  d.retimeDash(2.0, 0.25);
  for (let i = 1; i <= 14; i++) {
    const t = 2.0 + i / 60;
    d.retimeDash(t, Math.max(0.01, 2.25 - t));
    const layers = d.update(t, STAND);
    assert.equal(d.chosen, "dash", `stays in dash coil at frame ${i}`);
    const dl = layers.filter((l) => l.clip === "dash");
    assert.equal(dl.length, 1, "single dash track during coil");
    assert.ok(dl[0].time <= 0.0601, `coil stays at/before go marker (${dl[0].time})`);
  }

  // Server dash begins high-speed motion at t = 2.25 s; transitions into go -> land without track duplication.
  for (let i = 0; i < 14; i++) {
    const t = 2.25 + i / 60;
    // Simulate predict.ts smoothing dropping speed from 22 m/s down to 8 m/s mid-glide after 6 frames.
    const speed = i < 6 ? 22 : 8;
    const layers = d.update(t, { ...STAND, speed });
    assert.equal(d.chosen, "dash", `holds full leaping stride through smoothed glide at frame ${i}`);
    const dl = layers.filter((l) => l.clip === "dash");
    assert.equal(dl.length, 1, `no cross-fade restart on launch at frame ${i}`);
  }
  const midLeap = d.update(2.39, { ...STAND, speed: 8 }).find((l) => l.clip === "dash");
  assert.ok(midLeap && midLeap.time >= 0.18 && midLeap.time <= 0.30, `mid-leap pose reached (${midLeap?.time})`);

  // Casting F (cast_self) immediately after dash takes priority over lingering landing recovery.
  d.retimeCast(2.50, "cast_self", 0.22, true);
  d.update(2.51, STAND);
  assert.equal(d.chosen, "cast_self");

  // Refused dash (takeBack) cancels coil cleanly back to idle.
  d.update(4.0, STAND);
  d.retimeDash(4.0, 0.25);
  d.update(4.05, STAND);
  assert.equal(d.chosen, "dash");
  d.takeBack(4.06);
  d.update(4.07, STAND);
  assert.equal(d.chosen, "idle");
});

test("CastPredictor renderSynced holds E wind-up until renderHitTick and suppresses premature AreaPiece burst", () => {
  const book = new ProgramBook(balance as unknown as BalanceData);
  const rippleDef = (catalogue.programs as { id: string; def: ProgramDef }[]).find((p) => p.id === "ripple")?.def;
  assert.ok(rippleDef, "ripple program exists in catalogue");
  const info = book.info(rippleDef);
  assert.ok(info, "ripple ProgramInfo built");
  const cp = new CastPredictor({ tickRate: 30, windowTicks: 3, lineClear: () => true, width: 100, height: 100 });

  // Cast sent at est = 300 (renderTick = 295.5), target render hit tick = 309.
  cp.begin(1, info, 0, { sx: 10, sy: 10, ax: 12, ay: 10, target: null, team: "A" }, 300, { startTick: 295.5, hitTick: 309 });

  // At est = 307 (past old est-based t0 + windup + 1 = 306!), renderTick is still 302.5 (< 309).
  // Must draw ONLY the subtle wind-up circle (opacity <= 0.25), NEVER the full 0.90 AreaPiece burst yet!
  const beforeStamp: { shape: HoloShape; style: HoloStyle }[] = [];
  cp.draw(307, 1000, { x: 10, y: 10, r: 0.5 }, [], () => null, 0xff4f9a, (shape, style) => beforeStamp.push({ shape, style }), 302.5);
  assert.equal(beforeStamp.length, 1, "only wind-up telegraph drawn before stamp");
  assert.ok((beforeStamp[0].style.opacity ?? 1) <= 0.25, `subtle telegraph opacity=${beforeStamp[0].style.opacity}`);
  assert.ok((beforeStamp[0].style.progress ?? 0) > 0.4 && (beforeStamp[0].style.progress ?? 1) < 0.7);

  // On the exact stamp frame (renderTick = 309, releaseRenderSynced called): AreaPiece bursts at 0.90 opacity!
  cp.releaseRenderSynced(1, 1216);
  const onStamp: { shape: HoloShape; style: HoloStyle }[] = [];
  cp.draw(313.5, 1216, { x: 10, y: 10, r: 0.5 }, [], () => null, 0xff4f9a, (shape, style) => onStamp.push({ shape, style }), 309);
  assert.equal(onStamp.length, 1, "area burst drawn on stamp frame");
  assert.ok((onStamp[0].style.opacity ?? 0) >= 0.85, `full burst opacity=${onStamp[0].style.opacity}`);
});
