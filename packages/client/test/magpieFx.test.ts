import { describe, it } from "node:test";
import assert from "node:assert/strict";
import * as THREE from "three";
import { basicAttackSyncFor, hidesMeleeBolt } from "../src/game/basicAttackSync.ts";
import type { CastKind } from "../src/game/figureFx/types.ts";
import { FxLightPool } from "../src/game/fxLights.ts";
import type { HeroCast } from "../src/game/heroFx/heroKit.ts";
import { heroRenderConfigFor, resolveHeroPartStyle } from "../src/game/heroRenderConfig.ts";
import { heroFxKitOf } from "../src/game/heroFx/registry.ts";
import { MAGPIE_MELEE_HIT_MARKER, MAGPIE_RANGED_FIRE_MARKER } from "../src/game/magpieFx/attackSync.ts";
import { crook, makeGearGeo, makeJawGeo, makeSawArcGeo, makeSawGeo, makeShardGeo, TOOTH_V } from "../src/game/magpieFx/geometries.ts";
import { MAGPIE_KIT } from "../src/game/magpieFx/magpieKit.ts";
import { GROUND, POOL } from "../src/game/magpieFx/palette.ts";
import { aimOf } from "../src/game/magpieFx/scrap.ts";
import { BodyMotion } from "../src/game/sudoFx/bodyMotion.ts";
import type { BodyOffset } from "../src/game/sudoFx/bodyMotion.ts";
import type { CastShape } from "../src/game/sudoFx/castShape.ts";
import type { FxKit, FxMeshConfig } from "../src/game/sudoFx/fxKit.ts";

interface Drawn {
  pool: string;
  at: number;
  x: number;
  z: number;
  cfg: FxMeshConfig;
}

const SHARED_POOLS = new Set(["slashes", "arcLines", "spirals", "domeArcs", "fanBlades", "wisps", "cornerBrackets", "spinners", "starbursts", "domes", "columns", "lances", "helices", "whips", "seals", "dashRibbons"]);
const TEAM = 0xff4f9a;

/** A kit that records what is drawn through it instead of drawing. */
function recorder(): { fx: FxKit; drawn: Drawn[]; stops: number[]; kicks: number[]; ghosts: number[] } {
  const drawn: Drawn[] = [];
  const stops: number[] = [];
  const kicks: number[] = [];
  const ghosts: number[] = [];
  const noop = (): void => {};
  const fx = {
    lights: new FxLightPool(),
    sparks: { emit: noop, burst: noop, embers: noop, starFlare: noop },
    ghosts: { capture: (at: number) => (ghosts.push(at), true) },
    motion: new BodyMotion(),
    emit: (pool: string, at: number, _life: number, x: number, _y: number, z: number, _team: number, _accent: number, cfg: FxMeshConfig) => drawn.push({ pool, at, x, z, cfg }),
    scaledCount: (n: number) => n,
    triggerHitStop: (unitId: number) => stops.push(unitId),
    kick: (unitId: number) => kicks.push(unitId),
  } as unknown as FxKit;
  return { fx, drawn, stops, kicks, ghosts };
}

function cast(kind: CastKind, over: Partial<CastShape> = {}, ultimate = false): HeroCast {
  const shape: CastShape = { unitId: 7, ox: 10, oy: 20, ax: 14, ay: 20, ux: 1, uy: 0, yaw: Math.PI / 2, mx: 10.6, mh: 1.1, my: 20, radius: 0, angleDeg: 60, length: 0, width: 0.6, windup: 0.3, teamHex: TEAM, ...over };
  return { kind, shape, ultimate, dashLength: 5, sourceRoot: new THREE.Object3D() };
}

function bounds(geo: THREE.BufferGeometry): { maxR: number; minR: number; finite: boolean } {
  const p = geo.getAttribute("position");
  let maxR = 0;
  let minR = Infinity;
  let finite = true;
  for (let i = 0; i < p.count; i++) {
    const r = Math.hypot(p.getX(i), p.getZ(i));
    maxR = Math.max(maxR, r);
    minR = Math.min(minR, r);
    finite &&= Number.isFinite(p.getX(i) + p.getY(i) + p.getZ(i));
  }
  return { maxR, minR, finite };
}

describe("MAGPIE's effect shapes", () => {
  it("builds saw arcs whose teeth reach the unit radius and whose pattern is fixed", () => {
    for (const make of [makeSawGeo, makeGearGeo, makeJawGeo, makeShardGeo]) {
      const geo = make();
      const b = bounds(geo);
      assert.ok(b.finite);
      assert.ok(geo.getIndex()!.count % 3 === 0 && geo.getIndex()!.count > 0);
      assert.equal(geo.getAttribute("uv").count, geo.getAttribute("position").count);
    }
    const gear = bounds(makeGearGeo());
    assert.ok(gear.maxR <= 1 + 1e-6 && gear.maxR > 0.9, `gear teeth reach ${gear.maxR}`);
    assert.ok(Math.abs(gear.minR - 0.72) < 1e-6);
    // A jaw's teeth point inward, so the band is its outside.
    const jaw = bounds(makeJawGeo());
    assert.ok(Math.abs(jaw.maxR - 1) < 1e-6 && jaw.minR < 0.72);
    const a = makeSawGeo().getAttribute("position");
    const b = makeSawGeo().getAttribute("position");
    assert.deepEqual(Array.from(a.array as Float32Array), Array.from(b.array as Float32Array));
    assert.ok(crook(3) >= 0 && crook(3) < 1 && crook(3) !== crook(4));
  });

  it("marks teeth in UV.y above the band", () => {
    const geo = makeSawArcGeo({ span: Math.PI, teeth: 4, inner: 0.6, outer: 0.84 });
    const uv = geo.getAttribute("uv");
    const pos = geo.getAttribute("position");
    for (let i = 0; i < uv.count; i++) {
      const r = Math.hypot(pos.getX(i), pos.getZ(i));
      if (uv.getY(i) > TOOTH_V + 1e-6) assert.ok(r > 0.84, "a tooth tip lies outside the band");
      else assert.ok(r <= 0.84 + 1e-6);
    }
  });
});

describe("MAGPIE's effects kit", () => {
  it("is registered, brings its pools and draws only through pools that exist", () => {
    assert.equal(heroFxKitOf("magpie"), MAGPIE_KIT);
    assert.deepEqual(Object.keys(MAGPIE_KIT.pools).sort(), Object.values(POOL).sort());
    const r = recorder();
    MAGPIE_KIT.basicPrep(r.fx, 1, 7, 10, 1, 20, TEAM, 0.5);
    for (const step of [0, 1, 2]) MAGPIE_KIT.basicRangedRelease(r.fx, 1, 7, 10, 20, 10.6, 1.1, 20, 1, 0, TEAM, step);
    MAGPIE_KIT.basicMeleeWindup(r.fx, 1, 7, 1, 0, 0.2);
    for (const step of [0, 1]) MAGPIE_KIT.basicMeleeRelease(r.fx, 1, 7, 10, 20, 1, 0, TEAM, step, false);
    MAGPIE_KIT.basicHit(r.fx, 1, 9, 14, 1.15, 20, 1, 0, TEAM, 0, false, 10, 20);
    MAGPIE_KIT.basicHit(r.fx, 1, 9, 14, 1.15, 20, 1, 0, TEAM, 0, true);
    for (const kind of ["line", "cone", "circle", "target", "move", "self"] as const) {
      for (const ultimate of [false, true]) {
        const c = cast(kind, { radius: 3, length: 9 }, ultimate);
        MAGPIE_KIT.castAnticipation(r.fx, 1, c);
        MAGPIE_KIT.castRelease(r.fx, 1.3, c);
      }
    }
    MAGPIE_KIT.projectileFrame(r.fx, 1, 5, 10, 20, 12, 1.1, 20, 1, 0, TEAM, true);
    MAGPIE_KIT.dashFrame(r.fx, 1, 7, 12, 20, 1, 0, TEAM, true);
    MAGPIE_KIT.programHit(r.fx, 1, 9, 14, 1.15, 20, 1, 0, TEAM, "circle", true);
    MAGPIE_KIT.takeHit(r.fx, 1, 7, 10, 1.1, 20, -1, 0, 0xd8f53a, true);
    MAGPIE_KIT.kill(r.fx, 1, 14, 20, TEAM);
    MAGPIE_KIT.death(r.fx, 1, 10, 20, TEAM);
    MAGPIE_KIT.respawn(r.fx, 1, 10, 20, TEAM);
    const channel = { active: true, unitId: 7, figureId: "magpie", teamColor: TEAM, enemy: false, own: true, x: 10, y: 20, totalSeconds: 4, remainingSeconds: 2, progress: 0.5, anticipation: 0, startedAt: 0 };
    MAGPIE_KIT.uplinkChannel(r.fx, 1, channel, () => false, true);
    for (const kind of ["depart", "arrive", "break"] as const) MAGPIE_KIT.uplinkTransition(r.fx, 1, { kind, unitId: 7, figureId: "magpie", teamColor: TEAM, enemy: false, own: true, x: 10, y: 20 });

    assert.ok(r.drawn.length > 60);
    const own = new Set<string>(Object.values(POOL));
    for (const d of r.drawn) assert.ok(own.has(d.pool) || SHARED_POOLS.has(d.pool), `unknown pool ${d.pool}`);
    for (const pool of Object.values(POOL)) assert.ok(r.drawn.some((d) => d.pool === pool), `${pool} is never drawn`);
    for (const d of r.drawn) for (const v of Object.values(d.cfg)) assert.ok(Number.isFinite(v));
    assert.ok(r.stops.includes(9) && r.kicks.includes(7));
    assert.equal(r.ghosts.length, 2);
  });

  it("marks areas of effect on their exact size", () => {
    const r = recorder();
    MAGPIE_KIT.castRelease(r.fx, 1, cast("circle", { radius: 2.5 }));
    const crater = r.drawn.find((d) => d.pool === POOL.ground && d.cfg.p1 === GROUND.crater);
    assert.ok(crater && crater.cfg.sx0 === 2.5 && crater.cfg.sz0 === 2.5 && crater.x === 14 && crater.z === 20);

    r.drawn.length = 0;
    MAGPIE_KIT.castRelease(r.fx, 1, cast("line", { length: 8, width: 1.2 }));
    const fissure = r.drawn.find((d) => d.pool === POOL.ground && d.cfg.p1 === GROUND.fissure);
    assert.ok(fissure && fissure.cfg.sx0 === 0.6 && fissure.cfg.sz0 === 4 && fissure.x === 14 && fissure.cfg.ry === Math.PI / 2);

    r.drawn.length = 0;
    MAGPIE_KIT.castRelease(r.fx, 1, cast("cone", { radius: 5, angleDeg: 90 }));
    const gouge = r.drawn.find((d) => d.pool === POOL.ground && d.cfg.p1 === GROUND.gouge);
    assert.ok(gouge && gouge.cfg.sx0 === 5 && Math.abs((gouge.cfg.ex0 ?? 0) - Math.PI / 4) < 1e-9 && gouge.x === 10);
  });

  it("lifts what an uppercut hits and moves bodies back to their place", () => {
    const r = recorder();
    MAGPIE_KIT.basicHit(r.fx, 1, 9, 14, 1.15, 20, 1, 0, TEAM, 0, true);
    const out: BodyOffset = { x: 0, z: 0, lift: 0, tiltX: 0, tiltZ: 0 };
    assert.ok(r.fx.motion.sample(9, 1.06, out));
    assert.ok(out.lift > 0.05 && out.x > 0.05 && Math.abs(out.z) < 1e-9);
    assert.equal(r.fx.motion.sample(9, 1.5, out), false);
  });

  it("puts DOLORES on her right", () => {
    // Facing +z (north on the map, game y), her right is +x.
    const aim = aimOf(0, 3);
    assert.ok(Math.abs(aim.nx - 1) < 1e-9 && Math.abs(aim.ny) < 1e-9 && Math.abs(aim.yaw) < 1e-9);
  });
});

describe("MAGPIE on the hero shader", () => {
  it("is opted in with a ramp of her own and styles every part of her model", () => {
    const config = heroRenderConfigFor("magpie");
    assert.ok(config && config.maps.ramp === "ramp" && config.preferStage3d === false);
    // The three nodes of the delivered figure.
    const head = resolveHeroPartStyle(config, "head", "magpie_head");
    assert.ok(!head.isHair && head.outerSilhouetteOnly && head.rampRow === 1);
    // DOLORES carries the strongest rim, the team light and full ink at the match camera.
    const dolores = resolveHeroPartStyle(config, "dolores", "magpie_dolores");
    assert.ok(dolores.rimStrength >= 1.2 && dolores.matchOutlineWidth >= 1 && (dolores.emissiveScale ?? 0) > 1);
    assert.equal(resolveHeroPartStyle(config, "body", "magpie_body").rampRow, 7);
  });
});

describe("MAGPIE's basic-attack sync entry", () => {
  it("lands her clips' strike markers on the server's tick and hides the bolt up close", () => {
    const sync = basicAttackSyncFor("magpie");
    assert.ok(sync && sync.syncRanged && sync.syncMelee && sync.syncedArrival && sync.useGlbAttackDurations);
    assert.equal(sync.attackMarkers?.attack_ranged, MAGPIE_RANGED_FIRE_MARKER);
    assert.equal(sync.attackMarkers?.attack_melee, MAGPIE_MELEE_HIT_MARKER);
    assert.equal(sync.prepTrail?.seedBone, "socket_hand_r");
    assert.ok(sync.windupLeadRanged >= MAGPIE_RANGED_FIRE_MARKER - 1e-9 && sync.windupLeadMelee >= MAGPIE_MELEE_HIT_MARKER - 1e-9);
    assert.ok(hidesMeleeBolt("magpie"));
  });
});
