import { describe, it } from "node:test";
import assert from "node:assert/strict";
import * as THREE from "three";
import type { CastKind } from "../src/game/figureFx/types.ts";
import { FxLightPool } from "../src/game/fxLights.ts";
import type { HeroCast } from "../src/game/heroFx/heroKit.ts";
import { heroFxKitOf } from "../src/game/heroFx/registry.ts";
import { BodyMotion } from "../src/game/sudoFx/bodyMotion.ts";
import type { BodyOffset } from "../src/game/sudoFx/bodyMotion.ts";
import type { CastShape } from "../src/game/sudoFx/castShape.ts";
import type { FxKit, FxMeshConfig } from "../src/game/sudoFx/fxKit.ts";
import type { ActiveUplinkChannel } from "../src/game/uplinkState.ts";
import { VOLTY_POOLS } from "../src/game/voltyFx/fizz.ts";
import { BOLT, MARK, SHEET } from "../src/game/voltyFx/shaders.ts";
import { VOLTY_KIT } from "../src/game/voltyFx/voltyKit.ts";

interface Drawn {
  pool: string;
  at: number;
  life: number;
  x: number;
  y: number;
  z: number;
  cfg: FxMeshConfig;
}

const TEAM = 0xff4f9a;

/** A kit that records what is drawn through it instead of drawing. */
function recorder(): { fx: FxKit; drawn: Drawn[]; stops: number[]; kicks: number[] } {
  const drawn: Drawn[] = [];
  const stops: number[] = [];
  const kicks: number[] = [];
  const noop = (): void => {};
  const fx = {
    lights: new FxLightPool(),
    sparks: { emit: noop, burst: noop, embers: noop, starFlare: noop },
    ghosts: { capture: () => true },
    motion: new BodyMotion(),
    emit: (pool: string, at: number, life: number, x: number, y: number, z: number, _team: number, _accent: number, cfg: FxMeshConfig) => drawn.push({ pool, at, life, x, y, z, cfg }),
    scaledCount: (n: number) => n,
    triggerHitStop: (unitId: number) => stops.push(unitId),
    kick: (unitId: number) => kicks.push(unitId),
  } as unknown as FxKit;
  return { fx, drawn, stops, kicks };
}

function cast(kind: CastKind, over: Partial<CastShape> = {}, ultimate = false): HeroCast {
  const shape: CastShape = { unitId: 7, ox: 10, oy: 20, ax: 14, ay: 20, ux: 1, uy: 0, yaw: Math.PI / 2, mx: 10.6, mh: 0.8, my: 20, radius: 0, angleDeg: 60, length: 0, width: 0.6, windup: 0.3, teamHex: TEAM, ...over };
  return { kind, shape, ultimate, dashLength: 5, sourceRoot: new THREE.Object3D() };
}

describe("VOLTY's effects kit", () => {
  it("is registered and draws only through his own pools", () => {
    assert.equal(heroFxKitOf("volty"), VOLTY_KIT);
    assert.equal(VOLTY_KIT.prepBone, "socket_hand_r");
    const r = recorder();
    VOLTY_KIT.basicPrep(r.fx, 1, 7, 10, 1, 20, TEAM, 0.5);
    for (const step of [0, 1, 2]) VOLTY_KIT.basicRangedRelease(r.fx, 1, 7, 10, 20, 10.6, 0.8, 20, 1, 0, TEAM, step);
    VOLTY_KIT.basicMeleeWindup(r.fx, 1, 7, 1, 0, 0.2);
    for (const step of [0, 1]) VOLTY_KIT.basicMeleeRelease(r.fx, 1, 7, 10, 20, 1, 0, TEAM, step, false);
    VOLTY_KIT.basicHit(r.fx, 1, 9, 14, 1.15, 20, 1, 0, TEAM, 0, false, 10, 20);
    for (const kind of ["line", "cone", "circle", "target", "move", "self"] as const) {
      const c = cast(kind, { radius: 3, length: 9 });
      VOLTY_KIT.castAnticipation(r.fx, 1, c);
      VOLTY_KIT.castRelease(r.fx, 1.3, c);
    }
    const ult = cast("self", { radius: 4 }, true);
    VOLTY_KIT.castAnticipation(r.fx, 2, ult);
    VOLTY_KIT.castRelease(r.fx, 2.3, ult);
    VOLTY_KIT.projectileFrame(r.fx, 1, 3, 10, 20, 13, 1.1, 20, 1, 0, TEAM, true);
    VOLTY_KIT.dashFrame(r.fx, 1, 7, 12, 20, 1, 0, TEAM, true);
    VOLTY_KIT.programHit(r.fx, 1, 9, 14, 1.15, 20, 1, 0, TEAM, "cone", false);
    VOLTY_KIT.takeHit(r.fx, 1, 7, 10, 1.1, 20, -1, 0, 0xd8f53a, true);
    VOLTY_KIT.kill(r.fx, 1, 14, 20, TEAM);
    VOLTY_KIT.death(r.fx, 1, 10, 20, TEAM);
    VOLTY_KIT.respawn(r.fx, 1, 10, 20, TEAM);
    for (const kind of ["depart", "arrive", "break"] as const) {
      VOLTY_KIT.uplinkTransition(r.fx, 1, { kind, unitId: 7, figureId: "volty", teamColor: TEAM, enemy: false, own: true, x: 10, y: 20 });
    }
    assert.ok(r.drawn.length > 60);
    for (const d of r.drawn) assert.ok(d.pool in VOLTY_POOLS, `unknown pool ${d.pool}`);
  });

  it("draws every area at the size the rules use", () => {
    const r = recorder();
    const circle = cast("circle", { radius: 3.2 });
    VOLTY_KIT.castAnticipation(r.fx, 1, circle);
    const lid = r.drawn.find((d) => d.pool === "volty:sheets" && d.cfg.p1 === SHEET.lid);
    assert.ok(lid);
    assert.equal(lid.cfg.sx0, 3.2);
    assert.deepEqual([lid.x, lid.z], [14, 20], "the lid lies on the aim point");
    assert.equal(lid.cfg.p3, 0, "drawn in as a telegraph first");
    const can = r.drawn.find((d) => d.pool === "volty:marks" && d.cfg.p1 === MARK.can);
    assert.ok(can, "the lobbed can comes down on the spot");
    assert.ok(Math.abs(can.y + (can.cfg.vy ?? 0) * can.life - 0.5) < 1e-6, "and is at the ground when the cast releases");

    r.drawn.length = 0;
    const cone = cast("cone", { radius: 5, angleDeg: 150 });
    VOLTY_KIT.castRelease(r.fx, 1, cone);
    const fan = r.drawn.find((d) => d.cfg.p1 === SHEET.fan && d.pool === "volty:sheets");
    assert.ok(fan);
    assert.equal(fan.cfg.sz0, 5);
    assert.ok(Math.abs((fan.cfg.ex0 ?? 0) - (75 * Math.PI) / 180) < 1e-9, "half of the 150 degree fan");
    assert.deepEqual([fan.x, fan.z], [10, 20], "the fan opens from him");

    r.drawn.length = 0;
    const line = cast("line", { length: 8, width: 0.6 });
    VOLTY_KIT.castRelease(r.fx, 1, line);
    const bolts = r.drawn.filter((d) => d.pool === "volty:bolts" && d.cfg.p1 === BOLT.lightning);
    assert.ok(bolts.length >= 1);
    assert.ok(Math.abs((bolts[0].cfg.sz0 ?? 0) - (8 - 0.6)) < 1e-6, "the bolt runs from the can's mouth to the end of the line");

    r.drawn.length = 0;
    const self = cast("self", { radius: 4.5 }, true);
    VOLTY_KIT.castRelease(r.fx, 1, self);
    const pop = r.drawn.find((d) => d.pool === "volty:sheets" && d.cfg.p1 === SHEET.lid);
    assert.ok(pop);
    assert.equal(pop.cfg.sz0, 4.5);
    assert.equal(pop.cfg.p3, 1, "the lid pops on the release");
  });

  it("fills the emblem with the Uplink's progress and leaks fizz from the can", () => {
    const r = recorder();
    const channel: ActiveUplinkChannel = { active: true, unitId: 7, figureId: "volty", teamColor: TEAM, enemy: false, own: true, x: 10, y: 20, totalSeconds: 3, remainingSeconds: 1.2, progress: 0.6, anticipation: 0, startedAt: 0 };
    let asked = "";
    VOLTY_KIT.uplinkChannel(r.fx, 1, channel, (_id, bone, out) => {
      asked = bone;
      out.set(10.3, 0.9, 20.2);
      return true;
    }, true);
    assert.equal(asked, "socket_hand_r");
    const emblem = r.drawn.find((d) => d.pool === "volty:sheets" && d.cfg.p1 === SHEET.emblem);
    assert.ok(emblem);
    assert.equal(emblem.cfg.ex2, 0.6);
    assert.ok((emblem.cfg.tag ?? 0) > 0, "held from frame to frame, not re-born");
    assert.ok(VOLTY_KIT.uplinkMoteInterval(0.9, 0.5) < VOLTY_KIT.uplinkMoteInterval(0.2, 0));
  });

  it("holds the struck target, leaves his own body to his clips and kicks on his own casts", () => {
    const r = recorder();
    VOLTY_KIT.basicHit(r.fx, 1, 9, 14, 1.15, 20, 1, 0, TEAM, 2, false, 10, 20);
    assert.deepEqual(r.stops, [9]);
    VOLTY_KIT.basicMeleeWindup(r.fx, 1, 7, 1, 0, 0.2);
    VOLTY_KIT.basicMeleeRelease(r.fx, 1.2, 7, 10, 20, 1, 0, TEAM, 0, true);
    const offset: BodyOffset = { x: 0, z: 0, lift: 0, tiltX: 0, tiltZ: 0 };
    assert.equal(r.fx.motion.sample(7, 1.25, offset), false, "his lunge is in the clip, not pushed from the effect layer");
    assert.equal(r.fx.motion.sample(9, 1.05, offset), true);
    assert.ok(offset.x > 0, "the target is knocked along the shot");
    VOLTY_KIT.castRelease(r.fx, 1, cast("circle", { radius: 3 }));
    assert.deepEqual(r.kicks, [7]);
  });
});
