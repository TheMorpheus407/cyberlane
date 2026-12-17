import { describe, it } from "node:test";
import assert from "node:assert/strict";
import * as THREE from "three";
import type { CastKind } from "../src/game/figureFx/types.ts";
import { FxLightPool } from "../src/game/fxLights.ts";
import type { HeroCast } from "../src/game/heroFx/heroKit.ts";
import { heroFxKitOf } from "../src/game/heroFx/registry.ts";
import { makeCaseGeo, makeGroundDiscGeo, makeOvalDiscGeo, makeOvalFrameGeo, makeRibbonGeo, makeSeamGeo, makeSectorGeo, makeSpearGeo, OVAL_ASPECT } from "../src/game/opalFx/geometries.ts";
import { OPAL_KIT } from "../src/game/opalFx/opalKit.ts";
import { BLADE_HALF_ANGLE, POOL } from "../src/game/opalFx/pools.ts";
import { BodyMotion } from "../src/game/sudoFx/bodyMotion.ts";
import type { BodyOffset } from "../src/game/sudoFx/bodyMotion.ts";
import type { FxKit, FxMeshConfig } from "../src/game/sudoFx/fxKit.ts";

interface Emitted {
  pool: string;
  at: number;
  life: number;
  x: number;
  y: number;
  z: number;
  cfg: FxMeshConfig;
}

/** A substrate that records what her kit asks of it; it knows only the pools her kit declares. */
function recorder() {
  const emitted: Emitted[] = [];
  const scheduled: { dueAt: number; fn: (now: number) => void }[] = [];
  const hitStops: { unitId: number; seconds: number }[] = [];
  const kicks: number[] = [];
  let sparks = 0;
  const noop = (): void => {
    sparks++;
  };
  const fx = {
    lights: new FxLightPool(),
    sparks: { emit: noop, burst: noop, embers: noop, starFlare: noop },
    ghosts: { capture: () => true },
    motion: new BodyMotion(),
    schedule: (dueAt: number, fn: (now: number) => void) => void scheduled.push({ dueAt, fn }),
    emit: (pool: string, at: number, life: number, x: number, y: number, z: number, _team: number, _accent: number, cfg: FxMeshConfig) => {
      assert.ok(pool in OPAL_KIT.pools, `emit into unknown pool ${pool}`);
      emitted.push({ pool, at, life, x, y, z, cfg });
    },
    scaledCount: (n: number) => n,
    triggerHitStop: (unitId: number, _now: number, seconds: number) => void hitStops.push({ unitId, seconds }),
    kick: (unitId: number) => void kicks.push(unitId),
  } as unknown as FxKit;
  const run = (until: number): void => {
    for (const s of scheduled.splice(0)) if (s.dueAt <= until) s.fn(s.dueAt);
  };
  return { fx, emitted, scheduled, hitStops, kicks, run, sparkCalls: () => sparks };
}

interface CastOpts {
  ax: number;
  ay: number;
  radius: number;
  angleDeg: number;
  isUltimate: boolean;
}

/** A cast as the effect manager hands it to her kit: wind-up 0.2 s, from (10, 20) toward the aim point. */
function cast(kind: CastKind, extra: Partial<CastOpts> = {}): HeroCast {
  const o: CastOpts = { ax: 14, ay: 20, radius: 3, angleDeg: 60, isUltimate: false, ...extra };
  const dx = o.ax - 10;
  const dy = o.ay - 20;
  const dist = Math.hypot(dx, dy);
  const ux = dist > 1e-4 ? dx / dist : 1;
  const uy = dist > 1e-4 ? dy / dist : 0;
  return {
    kind,
    shape: { unitId: 1, ox: 10, oy: 20, ax: o.ax, ay: o.ay, ux, uy, yaw: Math.atan2(ux, uy), mx: 10.3, mh: 1.5, my: 20, radius: o.radius, angleDeg: o.angleDeg, length: 6, width: 0.6, windup: 0.2, teamHex: 0xff4f9a },
    ultimate: o.isUltimate,
    dashLength: 6,
    sourceRoot: null,
  };
}

/** What the manager does with a cast: the anticipation now, the release when the wind-up ends. */
function start(r: ReturnType<typeof recorder>, now: number, c: HeroCast): void {
  OPAL_KIT.castAnticipation(r.fx, now, c);
  r.fx.schedule(now + c.shape.windup, (at) => OPAL_KIT.castRelease(r.fx, at, c));
}

describe("OPAL's effect shapes", () => {
  it("builds every shape with positions, UVs and finite normals", () => {
    for (const geo of [makeOvalFrameGeo(), makeOvalDiscGeo(), makeGroundDiscGeo(), makeSectorGeo(1.15), makeRibbonGeo(), makeSeamGeo(), makeCaseGeo(), makeSpearGeo()]) {
      const pos = geo.getAttribute("position");
      assert.ok(pos.count >= 6);
      assert.equal(geo.getAttribute("uv").count, pos.count);
      for (const v of geo.getAttribute("normal").array as Float32Array) assert.ok(Number.isFinite(v));
    }
  });

  it("makes the mirror frame one perfect upright oval, taller than wide", () => {
    const geo = makeOvalFrameGeo();
    geo.computeBoundingBox();
    const box = geo.boundingBox as THREE.Box3;
    assert.ok(Math.abs(box.max.y - 1) < 1e-6 && Math.abs(box.min.y + 1) < 1e-6, "2 high");
    assert.ok(Math.abs(box.max.x - OVAL_ASPECT) < 1e-3 && Math.abs(box.min.x + OVAL_ASPECT) < 1e-3, "symmetric about its axis");
    assert.equal(box.max.z, 0);
  });

  it("keeps the melee plane exactly level", () => {
    const pos = makeSectorGeo(1.15).getAttribute("position");
    for (let i = 0; i < pos.count; i++) assert.equal(pos.getY(i), 0);
  });
});

describe("OPAL's kit on the substrate", () => {
  it("is registered and declares its own pools, under its own names", () => {
    assert.equal(heroFxKitOf("opal"), OPAL_KIT);
    assert.deepEqual(Object.keys(OPAL_KIT.pools).sort(), Object.values(POOL).sort());
    for (const name of Object.values(POOL)) assert.ok(name.startsWith("opal:"));
  });

  it("does not move her body for a basic attack: she stays still through the release", () => {
    const r = recorder();
    OPAL_KIT.basicMeleeWindup(r.fx, 5, 1, 1, 0, 0.2);
    OPAL_KIT.basicMeleeRelease(r.fx, 5, 1, 10, 20, 1, 0, 0xff4f9a, 0, true);
    OPAL_KIT.basicRangedRelease(r.fx, 5, 1, 10, 20, 10.3, 1.5, 20, 4, 0, 0xff4f9a, 2);
    const offset: BodyOffset = { x: 0, z: 0, lift: 0, tiltX: 0, tiltZ: 0 };
    assert.equal(r.fx.motion.sample(1, 5.05, offset), false);
    assert.ok(r.emitted.some((e) => e.pool === POOL.plane), "the level plane is drawn");
    assert.ok(r.emitted.some((e) => e.pool === POOL.spear) && r.emitted.some((e) => e.pool === POOL.ribbon));
  });

  it("mirrors the second melee cut and draws it lower", () => {
    const r = recorder();
    OPAL_KIT.basicMeleeRelease(r.fx, 5, 1, 10, 20, 1, 0, 0xff4f9a, 0, false);
    OPAL_KIT.basicMeleeRelease(r.fx, 6, 1, 10, 20, 1, 0, 0xff4f9a, 1, false);
    const [first, second] = r.emitted.filter((e) => e.pool === POOL.plane);
    assert.ok((first.cfg.sx0 ?? 0) > 0 && (second.cfg.sx0 ?? 0) < 0);
    assert.ok(second.y < first.y);
  });

  it("opens the oval frame on the hit, pushes the target and holds it; finishers hold longer", () => {
    const r = recorder();
    OPAL_KIT.basicHit(r.fx, 5, 9, 14, 1.15, 20, 4, 0, 0xff4f9a, 0, false);
    OPAL_KIT.basicHit(r.fx, 6, 9, 14, 1.15, 20, 4, 0, 0xff4f9a, 2, false);
    assert.ok(r.emitted.filter((e) => e.pool === POOL.frame).length >= 3);
    assert.deepEqual(r.hitStops.map((h) => h.unitId), [9, 9]);
    assert.ok(r.hitStops[1].seconds > r.hitStops[0].seconds);
    const offset: BodyOffset = { x: 0, z: 0, lift: 0, tiltX: 0, tiltZ: 0 };
    assert.equal(r.fx.motion.sample(9, 5.04, offset), true);
    assert.ok(offset.x > 0, "pushed along the shot");
  });

  it("draws a cast's anticipation at the key press and its release when the wind-up ends", () => {
    for (const kind of ["line", "cone", "circle", "target", "move", "self"] as const) {
      const r = recorder();
      start(r, 5, cast(kind));
      const before = r.emitted.length;
      assert.ok(before > 0, `${kind}: anticipation`);
      assert.equal(r.scheduled.length, 1);
      assert.ok(Math.abs(r.scheduled[0].dueAt - 5.2) < 1e-9, `${kind}: release on the wind-up's end`);
      r.run(5.2);
      assert.ok(r.emitted.length > before || r.sparkCalls() > 0, `${kind}: release`);
    }
  });

  it("sweeps the cone's mist blade from edge to edge at one constant speed", () => {
    const r = recorder();
    start(r, 5, cast("cone", { angleDeg: 90 }));
    r.run(5.2);
    const blade = r.emitted.filter((e) => e.pool === POOL.blade).pop() as Emitted;
    const half = Math.PI / 4;
    const yaw = Math.PI / 2;
    assert.ok(Math.abs((blade.cfg.ry ?? 0) - (yaw - half + BLADE_HALF_ANGLE)) < 1e-9, "starts on the left edge");
    const end = (blade.cfg.ry ?? 0) + (blade.cfg.vry ?? 0) * blade.life;
    assert.ok(Math.abs(end - (yaw + half - BLADE_HALF_ANGLE)) < 1e-9, "ends on the right edge; rotation is linear in time");
  });

  it("keeps a ground area's rim at the area's true radius", () => {
    const r = recorder();
    start(r, 5, cast("circle", { radius: 2.5 }));
    r.run(5.2);
    const pool = r.emitted.filter((e) => e.pool === POOL.ground).pop() as Emitted;
    assert.equal(pool.cfg.sx1, 2.5);
    assert.equal(pool.x, 14);
  });

  it("announces the ultimate with the tall mirror and a rim at its radius", () => {
    const r = recorder();
    start(r, 5, cast("circle", { isUltimate: true, radius: 6, ax: 10, ay: 20 }));
    assert.ok(r.emitted.some((e) => e.pool === POOL.mirror && e.y > 1.2));
    r.run(5.2);
    assert.ok(r.emitted.some((e) => e.pool === POOL.ground && e.cfg.sx0 === 6));
    assert.equal(OPAL_KIT.cutIn?.style?.className, "opal-look");
  });
});
