import { describe, it } from "node:test";
import assert from "node:assert/strict";
import * as THREE from "three";
import type { CastKind } from "../src/game/figureFx/types.ts";
import { FxLightPool } from "../src/game/fxLights.ts";
import type { HeroCast } from "../src/game/heroFx/heroKit.ts";
import { heroFxKitOf } from "../src/game/heroFx/registry.ts";
import { OMA_POOLS } from "../src/game/omaFx/draft.ts";
import { OMA_KIT } from "../src/game/omaFx/omaKit.ts";
import { SHEET } from "../src/game/omaFx/shaders.ts";
import { BodyMotion } from "../src/game/sudoFx/bodyMotion.ts";
import type { BodyOffset } from "../src/game/sudoFx/bodyMotion.ts";
import type { CastShape } from "../src/game/sudoFx/castShape.ts";
import type { FxKit, FxMeshConfig } from "../src/game/sudoFx/fxKit.ts";

interface Drawn {
  pool: string;
  at: number;
  life: number;
  x: number;
  z: number;
  cfg: FxMeshConfig;
}

const SHARED_POOLS = new Set(["slashes", "arcLines", "spirals", "domeArcs", "fanBlades", "wisps", "cornerBrackets", "spinners", "starbursts", "domes", "columns", "lances", "helices", "whips", "seals", "dashRibbons"]);

/** A kit that records what is drawn through it instead of drawing. */
function recorder(): { fx: FxKit; drawn: Drawn[]; stops: number[]; kicks: number[]; ghosts: number } {
  const out = { drawn: [] as Drawn[], stops: [] as number[], kicks: [] as number[], ghosts: 0 };
  const noop = (): void => {};
  const fx = {
    lights: new FxLightPool(),
    sparks: { emit: noop, burst: noop, embers: noop, starFlare: noop },
    ghosts: { capture: () => (out.ghosts++, true) },
    motion: new BodyMotion(),
    emit: (pool: string, at: number, life: number, x: number, _y: number, z: number, _team: number, _accent: number, cfg: FxMeshConfig) => out.drawn.push({ pool, at, life, x, z, cfg }),
    scaledCount: (n: number) => n,
    triggerHitStop: (unitId: number) => out.stops.push(unitId),
    kick: (unitId: number) => out.kicks.push(unitId),
  } as unknown as FxKit;
  return { fx, ...out, get ghosts() { return out.ghosts; } };
}

function cast(kind: CastKind, over: Partial<CastShape> = {}, ultimate = false): HeroCast {
  const shape: CastShape = { unitId: 7, ox: 10, oy: 20, ax: 14, ay: 20, ux: 1, uy: 0, yaw: Math.PI / 2, mx: 10.6, mh: 1.1, my: 20, radius: 0, angleDeg: 60, length: 0, width: 0.6, windup: 0.3, teamHex: 0xff4f9a, ...over };
  return { kind, shape, ultimate, dashLength: 5, sourceRoot: new THREE.Object3D() };
}

describe("OMA's effects kit", () => {
  it("is registered and draws only through pools that exist", () => {
    assert.equal(heroFxKitOf("oma"), OMA_KIT);
    const r = recorder();
    OMA_KIT.basicPrep(r.fx, 1, 7, 10, 1, 20, 0xff4f9a, 0.5);
    OMA_KIT.basicRangedRelease(r.fx, 1, 7, 10, 20, 10.6, 1.1, 20, 1, 0, 0xff4f9a, 2);
    OMA_KIT.basicMeleeWindup(r.fx, 1, 7, 1, 0, 0.2);
    OMA_KIT.basicMeleeRelease(r.fx, 1, 7, 10, 20, 1, 0, 0xff4f9a, 1, false);
    OMA_KIT.basicHit(r.fx, 1, 9, 14, 1.15, 20, 1, 0, 0xff4f9a, 0, false, 10, 20);
    for (const kind of ["line", "cone", "circle", "target", "move", "self"] as const) {
      const c = cast(kind, { radius: 3, length: 9 });
      OMA_KIT.castAnticipation(r.fx, 1, c);
      OMA_KIT.castRelease(r.fx, 1.3, c);
    }
    const ult = cast("self", { radius: 4 }, true);
    OMA_KIT.castAnticipation(r.fx, 2, ult);
    OMA_KIT.castRelease(r.fx, 2.3, ult);
    OMA_KIT.projectileFrame(r.fx, 1, 3, 10, 20, 13, 1.1, 20, 1, 0, 0xff4f9a, true);
    OMA_KIT.dashFrame(r.fx, 1, 7, 12, 20, 1, 0, 0xff4f9a, true);
    OMA_KIT.programHit(r.fx, 1, 9, 14, 1.15, 20, 1, 0, 0xff4f9a, "cone", false);
    OMA_KIT.takeHit(r.fx, 1, 7, 10, 1.1, 20, -1, 0, 0xd8f53a, true);
    OMA_KIT.kill(r.fx, 1, 14, 20, 0xff4f9a);
    OMA_KIT.death(r.fx, 1, 10, 20, 0xff4f9a);
    OMA_KIT.respawn(r.fx, 1, 10, 20, 0xff4f9a);
    assert.ok(r.drawn.length > 30);
    for (const d of r.drawn) assert.ok(SHARED_POOLS.has(d.pool) || d.pool in OMA_POOLS, `unknown pool ${d.pool}`);
    assert.equal(r.ghosts, 1, "the glide leaves one afterimage");
  });

  it("draws every area at the size the rules use", () => {
    const r = recorder();
    const circle = cast("circle", { radius: 3.2 });
    OMA_KIT.castAnticipation(r.fx, 1, circle);
    OMA_KIT.castRelease(r.fx, 1.3, circle);
    const stamps = r.drawn.filter((d) => d.pool === "oma:sheets" && d.cfg.p1 === SHEET.stamp);
    assert.equal(stamps.length, 2);
    for (const s of stamps) {
      assert.equal(s.cfg.sx0, 3.2);
      assert.equal(s.cfg.sz0, 3.2);
      assert.deepEqual([s.x, s.z], [14, 20], "the stamp lies on the aim point");
    }

    r.drawn.length = 0;
    const cone = cast("cone", { radius: 5, angleDeg: 150 });
    OMA_KIT.castAnticipation(r.fx, 1, cone);
    const compass = r.drawn.find((d) => d.cfg.p1 === SHEET.compass);
    assert.ok(compass);
    assert.equal(compass.cfg.sz0, 5);
    assert.ok(Math.abs((compass.cfg.ex0 ?? 0) - (75 * Math.PI) / 180) < 1e-9, "half of the 150 degree sweep");
    assert.deepEqual([compass.x, compass.z], [10, 20], "the compass turns on her");

    r.drawn.length = 0;
    const self = cast("self", { radius: 4.5 }, true);
    OMA_KIT.castRelease(r.fx, 1, self);
    const plan = r.drawn.find((d) => d.cfg.p1 === SHEET.plan);
    assert.ok(plan);
    assert.equal(plan.cfg.sz0, 4.5);
    assert.equal(plan.cfg.p3, 1, "the ultimate draws the full plan");
  });

  it("ends the compass sweep on the release when the wind-up is long enough, never before the key press", () => {
    for (const windup of [0.1, 0.3, 0.45]) {
      const r = recorder();
      OMA_KIT.castAnticipation(r.fx, 5, cast("cone", { radius: 5, windup }));
      const compass = r.drawn.find((d) => d.cfg.p1 === SHEET.compass);
      assert.ok(compass);
      assert.ok(compass.at >= 5);
      const armArrives = compass.at + compass.life * 0.26;
      if (windup >= 0.3) assert.ok(Math.abs(armArrives - (5 + windup)) < 1e-6);
      else assert.ok(armArrives >= 5 + windup);
    }
  });

  it("holds the struck target, steps her into a thrust and kicks only on her own casts", () => {
    const r = recorder();
    OMA_KIT.basicHit(r.fx, 1, 9, 14, 1.15, 20, 1, 0, 0xff4f9a, 2, false, 10, 20);
    assert.deepEqual(r.stops, [9]);
    OMA_KIT.basicRangedRelease(r.fx, 1, 7, 10, 20, 10.6, 1.1, 20, 1, 0, 0xff4f9a, 0);
    const offset: BodyOffset = { x: 0, z: 0, lift: 0, tiltX: 0, tiltZ: 0 };
    r.fx.motion.sample(7, 1.05, offset);
    assert.ok(offset.x > 0, "a thrust carries her toward the target");
    OMA_KIT.castRelease(r.fx, 1, cast("circle", { radius: 3 }));
    assert.deepEqual(r.kicks, [7]);
  });
});
