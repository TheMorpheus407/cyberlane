import { describe, it } from "node:test";
import assert from "node:assert/strict";
import * as THREE from "three";
import { FxLightPool } from "../src/game/fxLights.ts";
import type { CastKind } from "../src/game/figureFx/types.ts";
import type { HeroCast } from "../src/game/heroFx/heroKit.ts";
import { HERO_FX_KITS, heroFxKitOf } from "../src/game/heroFx/registry.ts";
import { makeAnnulusGeo, makeStripGeo } from "../src/game/mvpFx/geometries.ts";
import { MVP_BRASS } from "../src/game/mvpFx/palette.ts";
import { BodyMotion } from "../src/game/sudoFx/bodyMotion.ts";
import type { BodyOffset } from "../src/game/sudoFx/bodyMotion.ts";
import type { CastShape } from "../src/game/sudoFx/castShape.ts";
import type { FxKit, FxMeshConfig } from "../src/game/sudoFx/fxKit.ts";
import { HologramGhostPool } from "../src/game/sudoFx/ghostSnapshot.ts";
import { SudoSparkPool } from "../src/game/sudoFx/sparks.ts";
import type { ActiveUplinkChannel, UplinkTransition } from "../src/game/uplinkState.ts";

interface Emitted {
  pool: string;
  life: number;
  accent: number;
  cfg: FxMeshConfig;
}

/** The substrate as a kit sees it, recording what a kit draws; `run` plays the scheduled calls up to a time. */
class RecordingFx implements FxKit {
  readonly scene = new THREE.Scene();
  readonly lights = new FxLightPool();
  readonly sparks = new SudoSparkPool(this.scene);
  readonly ghosts = new HologramGhostPool(this.scene);
  readonly motion = new BodyMotion();
  readonly emitted: Emitted[] = [];
  readonly hitStops: number[] = [];
  readonly kicks: number[] = [];
  private readonly due: { at: number; fn: (now: number) => void }[] = [];

  schedule(dueAt: number, fn: (now: number) => void): void {
    this.due.push({ at: dueAt, fn });
  }
  emit(pool: string, _now: number, life: number, _x: number, _y: number, _z: number, _teamHex: number, accentHex: number, cfg: FxMeshConfig): void {
    this.emitted.push({ pool, life, accent: accentHex, cfg });
  }
  scaledCount(n: number): number {
    return n;
  }
  triggerHitStop(unitId: number): void {
    this.hitStops.push(unitId);
  }
  kick(unitId: number): void {
    this.kicks.push(unitId);
  }
  run(until: number): void {
    for (const d of this.due.splice(0)) {
      if (d.at <= until) d.fn(d.at);
      else this.due.push(d);
    }
  }
}

const TEAM = 0xff4f9a;
const CAST_KINDS: readonly CastKind[] = ["line", "cone", "circle", "target", "move", "self"];

function shape(): CastShape {
  return { unitId: 7, ox: 10, oy: 20, ax: 14, ay: 20, ux: 1, uy: 0, yaw: Math.PI / 2, mx: 10.4, mh: 1.3, my: 20, radius: 3, angleDeg: 60, length: 8, width: 0.6, windup: 0.15, teamHex: TEAM };
}

function cast(kind: CastKind, ultimate: boolean): HeroCast {
  return { kind, shape: shape(), ultimate, dashLength: 3, sourceRoot: null };
}

function transition(kind: UplinkTransition["kind"]): UplinkTransition {
  return { kind, unitId: 7, figureId: "mvp", teamColor: TEAM, enemy: false, own: true, x: 10, y: 20 };
}

function channel(progress: number, anticipation: number): ActiveUplinkChannel {
  return { active: true, unitId: 7, figureId: "mvp", teamColor: TEAM, enemy: false, own: true, x: 10, y: 20, totalSeconds: 5, remainingSeconds: 5 * (1 - progress), progress, anticipation, startedAt: 0 };
}

/** Plays every beat of a kit once and returns what it drew. */
function playWholeKit(id: string): RecordingFx {
  const kit = heroFxKitOf(id);
  assert.ok(kit);
  const fx = new RecordingFx();
  kit.basicPrep(fx, 1, 7, 10.4, 1.3, 20, TEAM, 0.5);
  for (let step = 0; step < 3; step++) {
    kit.basicRangedRelease(fx, 1, 7, 10, 20, 10.4, 1.3, 20, 1, 0, TEAM, step);
    kit.basicHit(fx, 1.2, 9, 15, 1.15, 20, 1, 0, TEAM, step, false, 10, 20);
  }
  kit.basicMeleeWindup(fx, 1, 7, 1, 0, 0.2);
  for (let step = 0; step < 2; step++) {
    kit.basicMeleeRelease(fx, 1.2, 7, 10, 20, 1, 0, TEAM, step, step === 0);
    kit.basicHit(fx, 1.2, 9, 11, 1.15, 20, 1, 0, TEAM, step, true);
  }
  for (const kind of CAST_KINDS) {
    kit.castAnticipation(fx, 2, cast(kind, false));
    kit.castRelease(fx, 2.15, cast(kind, false));
  }
  kit.castAnticipation(fx, 3, cast("self", true));
  kit.castRelease(fx, 3.15, cast("self", true));
  kit.projectileFrame(fx, 3, 41, 10, 20, 12, 1.1, 20, 1, 0, TEAM, true);
  kit.dashFrame(fx, 3, 7, 11, 20, 1, 0, TEAM, true);
  kit.programHit(fx, 3, 9, 15, 1.15, 20, 1, 0, TEAM, "line", false);
  kit.programHit(fx, 3, 9, 15, 1.15, 20, 1, 0, TEAM, "nova", true);
  kit.uplinkChannel(fx, 4, channel(0.3, 0), () => false, true);
  kit.uplinkChannel(fx, 4, channel(0.97, 0.6), () => false, false);
  kit.uplinkTransition(fx, 5, transition("depart"));
  kit.uplinkTransition(fx, 5, transition("arrive"));
  kit.uplinkTransition(fx, 5, transition("break"));
  kit.takeHit(fx, 6, 7, 10, 1.12, 20, 1, 0, 0xd8f53a, true);
  kit.kill(fx, 6, 15, 20, TEAM);
  kit.death(fx, 6, 10, 20, TEAM);
  kit.respawn(fx, 7, 10, 20, TEAM);
  fx.run(60);
  return fx;
}

describe("MVP in the registry of kits", () => {
  it("has a kit with a cut-in plate and pools named for her", () => {
    const kit = heroFxKitOf("mvp");
    assert.ok(kit);
    assert.equal(kit, HERO_FX_KITS.mvp);
    assert.ok(kit.cutIn?.tag.startsWith("MVP"));
    assert.equal(kit.prepBone, "socket_hand_r");
    for (const name of Object.keys(kit.pools)) assert.ok(name.startsWith("mvp:"), name);
    for (const [id, other] of Object.entries(HERO_FX_KITS)) {
      if (id !== "mvp") for (const name of Object.keys(other.pools)) assert.ok(!(name in kit.pools), `${name} is declared twice`);
    }
  });
});

describe("MVP's effects kit", () => {
  it("draws every beat with her own shapes in brass, never with SUDO's", () => {
    const fx = playWholeKit("mvp");
    const own = new Set(Object.keys(HERO_FX_KITS.mvp.pools));
    assert.ok(fx.emitted.length > 80, `only ${fx.emitted.length} shapes for a whole kit`);
    for (const e of fx.emitted) {
      assert.ok(own.has(e.pool), `${e.pool} is not one of MVP's pools`);
      assert.equal(e.accent, MVP_BRASS);
      assert.ok(e.life > 0);
    }
    for (const pool of own) assert.ok(fx.emitted.some((e) => e.pool === pool), `${pool} is never used`);
  });

  it("answers hits with a hit-stop on the target and casts with a camera kick for the caster", () => {
    const fx = playWholeKit("mvp");
    assert.ok(fx.hitStops.length >= 7);
    assert.ok(fx.hitStops.every((id) => id === 9));
    assert.ok(fx.kicks.length >= 5);
    assert.ok(fx.kicks.every((id) => id === 7));
  });

  it("returns her drawn body exactly to her unit after every push", () => {
    const fx = playWholeKit("mvp");
    const out: BodyOffset = { x: 0, z: 0, lift: 0, tiltX: 0, tiltZ: 0 };
    assert.equal(fx.motion.sample(7, 30, out), false);
    assert.equal(fx.motion.sample(9, 30, out), false);
  });

  it("builds a strip along +Z and an annulus whose seam lies behind +Z", () => {
    const strip = makeStripGeo();
    strip.computeBoundingBox();
    assert.deepEqual(strip.boundingBox?.min.toArray(), [-0.5, 0, 0]);
    assert.deepEqual(strip.boundingBox?.max.toArray(), [0.5, 0, 1]);

    const ring = makeAnnulusGeo(0.5, 8);
    const pos = ring.getAttribute("position");
    const uv = ring.getAttribute("uv");
    assert.equal(pos.count, 18);
    // UV.x 0.5 is the middle column: it lies on +Z, inner vertex first.
    assert.equal(uv.getX(8), 0.5);
    assert.ok(Math.abs(pos.getX(8)) < 1e-6);
    assert.ok(Math.abs(pos.getZ(8) - 0.5) < 1e-6);
    assert.ok(Math.abs(pos.getZ(9) - 1) < 1e-6);
    assert.ok(pos.getZ(0) < 0);
  });
});

describe("SUDO's kit behind the shared table", () => {
  it("still draws with the substrate's own pools only", () => {
    const fx = playWholeKit("sudo");
    assert.ok(fx.emitted.length > 80);
    for (const e of fx.emitted) assert.ok(!e.pool.includes(":"), `${e.pool} belongs to another kit`);
  });
});
