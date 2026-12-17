import { describe, it } from "node:test";
import assert from "node:assert/strict";
import * as THREE from "three";
import { FxLightPool } from "../src/game/fxLights.ts";
import type { CastKind } from "../src/game/figureFx/types.ts";
import { basicShotFrame } from "../src/game/haloFx/basicAttackFx.ts";
import { atMic, GESTURE } from "../src/game/haloFx/countInFx.ts";
import { ROW_BARS, RING_BARS, aimOf, spanOf } from "../src/game/haloFx/draw.ts";
import { autographPoint, makeArcBandGeo, makeAutographGeo, makeBarRingGeo, makeBarRowGeo, makeDiscQuadGeo, makeStripGeo } from "../src/game/haloFx/geometries.ts";
import { HALO_KIT } from "../src/game/haloFx/haloKit.ts";
import { CABLE_LENGTH, cableSag, IN_FIST, micFrame, micHeadOf, swingRibbon } from "../src/game/haloFx/micFx.ts";
import { hitLookFor } from "../src/game/haloFx/programHitFx.ts";
import { liveBars, uplinkMoteInterval } from "../src/game/haloFx/uplinkFx.ts";
import { BodyMotion } from "../src/game/sudoFx/bodyMotion.ts";
import type { BoneWorld, HeroCast, HeroFxKit } from "../src/game/heroFx/heroKit.ts";
import { HERO_FX_KITS, heroFxKitOf } from "../src/game/heroFx/registry.ts";
import { CLOCK_SLACK } from "../src/game/sudoFx/fxKit.ts";
import type { FxKit, FxMeshConfig } from "../src/game/sudoFx/fxKit.ts";
import { HologramGhostPool } from "../src/game/sudoFx/ghostSnapshot.ts";
import { SudoSparkPool } from "../src/game/sudoFx/sparks.ts";

interface Emitted {
  pool: string;
  born: number;
  life: number;
  cfg: FxMeshConfig;
}

/** A substrate that records what a kit draws instead of drawing it. */
class RecordingKit implements FxKit {
  readonly scene = new THREE.Scene();
  readonly lights = new FxLightPool();
  readonly sparks = new SudoSparkPool(this.scene);
  readonly ghosts = new HologramGhostPool(this.scene);
  readonly motion = new BodyMotion();
  readonly emitted: Emitted[] = [];
  readonly hitStops: number[] = [];
  kicks = 0;

  emit(pool: string, now: number, life: number, _x: number, _y: number, _z: number, _teamHex: number, _accentHex: number, cfg: FxMeshConfig): void {
    this.emitted.push({ pool, born: now, life, cfg });
  }
  schedule(dueAt: number, fn: (now: number) => void): void {
    fn(dueAt);
  }
  scaledCount(n: number): number {
    return n;
  }
  triggerHitStop(unitId: number): void {
    this.hitStops.push(unitId);
  }
  kick(): void {
    this.kicks++;
  }
}

function castOf(kind: CastKind, ultimate = false): HeroCast {
  return {
    kind,
    ultimate,
    dashLength: 5,
    sourceRoot: null,
    shape: {
      unitId: 7,
      ox: 0,
      oy: 0,
      ax: 4,
      ay: 3,
      ux: 0.8,
      uy: 0.6,
      yaw: Math.atan2(0.8, 0.6),
      mx: 0.3,
      mh: 1.3,
      my: 0.2,
      radius: 3,
      angleDeg: 70,
      length: 8,
      width: 0.8,
      windup: 0.15,
      teamHex: 0xff4f9a,
    },
  };
}

const CAST_KINDS: readonly CastKind[] = ["line", "cone", "circle", "target", "move", "self"];

describe("figure effect kits", () => {
  it("has a kit for SUDO and for HALO and none for a figure without one", () => {
    assert.ok(heroFxKitOf("sudo"));
    assert.equal(heroFxKitOf("halo"), HALO_KIT);
    assert.equal(heroFxKitOf("no-such-figure"), null);
    assert.equal(heroFxKitOf(null), null);
  });

  it("gives every kit pool a name of its own figure, used once", () => {
    const seen = new Set<string>();
    for (const [id, kit] of Object.entries(HERO_FX_KITS)) {
      for (const [name, spec] of Object.entries(kit.pools)) {
        if (id === "halo") assert.ok(name.startsWith("halo:"), name);
        assert.ok(!seen.has(name), name);
        seen.add(name);
        assert.ok(spec.count > 0);
      }
    }
    assert.ok(Object.keys(HALO_KIT.pools).length >= 6);
  });

  it("draws only into pools that exist: the shared ones or the kit's own", () => {
    const shared = new Set(["slashes", "arcLines", "spirals", "domeArcs", "fanBlades", "wisps", "cornerBrackets", "spinners", "starbursts", "domes", "columns", "lances", "helices", "whips", "seals", "dashRibbons"]);
    const own = new Set<string>(Object.keys(HALO_KIT.pools));
    const kit = new RecordingKit();
    drawEverything(HALO_KIT, kit, 10);
    assert.ok(kit.emitted.length > 40);
    for (const e of kit.emitted) assert.ok(shared.has(e.pool) || own.has(e.pool), e.pool);
  });
});

function drawEverything(figureKit: HeroFxKit, kit: FxKit, now: number): void {
  for (const step of [0, 1, 2]) {
    figureKit.basicPrep(kit, now, 7, 0.3, 1.3, 0.2, 0xff4f9a, 0.5);
    figureKit.basicRangedRelease(kit, now, 7, 0, 0, 0.3, 1.3, 0.2, 1, 0, 0xff4f9a, step);
    figureKit.basicMeleeWindup(kit, now, 7, 1, 0, 0.2);
    figureKit.basicMeleeRelease(kit, now, 7, 0, 0, 1, 0, 0xff4f9a, step, step === 0);
    figureKit.basicHit(kit, now, 9, 5, 1.15, 0, 1, 0, 0xff4f9a, step, step === 1, 0, 0);
  }
  for (const kind of CAST_KINDS) {
    figureKit.castAnticipation(kit, now, castOf(kind));
    figureKit.castRelease(kit, now + 0.15, castOf(kind));
    figureKit.programHit(kit, now, 9, 4, 1.15, 3, 1, 0, 0xff4f9a, kind, false);
  }
  figureKit.castAnticipation(kit, now, castOf("self", true));
  figureKit.castRelease(kit, now + 0.15, castOf("self", true));
  figureKit.programHit(kit, now, 9, 4, 1.15, 3, 1, 0, 0xff4f9a, "nova", true);
  figureKit.projectileFrame(kit, now, 3, 0, 0, 2, 1.1, 0, 1, 0, 0xff4f9a, true);
  figureKit.dashFrame(kit, now, 7, 1, 0, 1, 0, 0xff4f9a, true);
  figureKit.basicShotFrame?.(kit, now, 5, 2, 1.2, 0, 1, 0, 0xff4f9a, 0);
  figureKit.figureFrame?.(kit, now, 7, 0, 0, 0xff4f9a, () => false);
  figureKit.uplinkChannel(
    kit,
    now,
    { active: true, unitId: 7, figureId: "halo", teamColor: 0xff4f9a, enemy: false, own: true, x: 0, y: 0, totalSeconds: 4, remainingSeconds: 1, progress: 0.75, anticipation: 0.2, startedAt: 0 },
    () => false,
    true,
  );
  for (const transition of ["depart", "arrive", "break"] as const) {
    figureKit.uplinkTransition(kit, now, { kind: transition, unitId: 7, figureId: "halo", teamColor: 0xff4f9a, enemy: false, own: true, x: 0, y: 0 });
  }
  figureKit.takeHit(kit, now, 7, 0, 1.12, 0, 1, 0, 0xd8f53a, true);
  figureKit.kill(kit, now, 3, 3, 0xff4f9a);
  figureKit.death(kit, now, 0, 0, 0xff4f9a);
  figureKit.respawn(kit, now, 0, 0, 0xff4f9a);
}

describe("HALO's kit", () => {
  it("draws a wind-up picture and a release for every cast kind", () => {
    for (const kind of CAST_KINDS) {
      const kit = new RecordingKit();
      HALO_KIT.castAnticipation(kit, 10, castOf(kind));
      const before = kit.emitted.length;
      assert.ok(before > 0, `${kind} anticipation`);
      HALO_KIT.castRelease(kit, 10.15, castOf(kind));
      assert.ok(kit.emitted.length > before, `${kind} release`);
    }
  });

  it("never gives an effect a birth further ahead than the substrate keeps", () => {
    const kit = new RecordingKit();
    drawEverything(HALO_KIT, kit, 10);
    for (const e of kit.emitted) {
      const ahead = e.born - (e.born > 10.14 ? 10.15 : 10);
      assert.ok(ahead < CLOCK_SLACK, `${e.pool} is born ${ahead.toFixed(2)} s ahead`);
      assert.ok(e.life > 0);
    }
  });

  it("stops the target on a basic hit, longer on a finisher, and never the attacker", () => {
    const kit = new RecordingKit();
    HALO_KIT.basicHit(kit, 10, 9, 5, 1.15, 0, 1, 0, 0xff4f9a, 0, false, 0, 0);
    HALO_KIT.basicHit(kit, 10, 9, 5, 1.15, 0, 1, 0, 0xff4f9a, 2, false, 0, 0);
    assert.deepEqual(kit.hitStops, [9, 9]);
  });

  it("flies the basic shot as one tagged pulse with a ring on its head, longer for the finisher", () => {
    const first = new RecordingKit();
    basicShotFrame(first, 10, 42, 3, 1.2, 0, 1, 0, 0xff4f9a, 0);
    basicShotFrame(first, 10.016, 42, 3.4, 1.2, 0, 1, 0, 0xff4f9a, 0);
    const finisher = new RecordingKit();
    basicShotFrame(finisher, 10, 43, 3, 1.2, 0, 1, 0, 0xff4f9a, 2);
    const pulse = (k: RecordingKit): Emitted[] => k.emitted.filter((e) => e.pool === "halo:wave");
    assert.equal(pulse(first).length, 2);
    assert.ok((pulse(first)[0].cfg.tag ?? 0) > 0);
    assert.equal(pulse(first)[0].cfg.tag, pulse(first)[1].cfg.tag, "one shot is one mesh, frame after frame");
    assert.notEqual(pulse(first)[0].cfg.tag, pulse(finisher)[0].cfg.tag);
    assert.ok((pulse(finisher)[0].cfg.sz0 ?? 0) > (pulse(first)[0].cfg.sz0 ?? 0));
    assert.equal(first.emitted.filter((e) => e.pool === "halo:rings").length, 2);
  });

  it("no longer draws anything along the lane on the hit itself", () => {
    const shot = new RecordingKit();
    HALO_KIT.basicHit(shot, 10, 9, 5, 1.15, 0, 1, 0, 0xff4f9a, 0, false, 0, 0);
    assert.equal(shot.emitted.filter((e) => e.pool === "halo:wave").length, 0);
    assert.ok(shot.emitted.some((e) => e.pool === "halo:rings"));
  });

  it("draws the cable from wrist to mic when the mic has left his fist, and not while he holds it", () => {
    const bones = (grip: number): BoneWorld => (_unit, bone, out) => {
      out.set(bone === "rightHand" ? 0 : bone === "mic" ? grip : grip + 0.2, 1.1, 0);
      return true;
    };
    const thrown = new RecordingKit();
    micFrame(thrown, 10, 71, 0, 0, 0xff4f9a, bones(1.3));
    const cable = thrown.emitted.filter((e) => e.pool === "halo:cable");
    assert.equal(cable.length, 2);
    assert.notEqual(cable[0].cfg.tag, cable[1].cfg.tag);
    for (const piece of cable) assert.ok((piece.cfg.tag ?? 0) > 0 && (piece.cfg.ex0 ?? 0) === 1);
    const held = new RecordingKit();
    micFrame(held, 10, 72, 0, 0, 0xff4f9a, bones(0.03));
    assert.equal(held.emitted.filter((e) => e.pool === "halo:cable").length, 0);
    const noBones = new RecordingKit();
    micFrame(noBones, 10, 73, 0, 0, 0xff4f9a, () => false);
    assert.equal(noBones.emitted.length, 0);
  });

  it("lets a slack cable sag and pulls a stretched one straight", () => {
    assert.equal(cableSag(CABLE_LENGTH), 0);
    assert.equal(cableSag(CABLE_LENGTH + 1), 0);
    assert.ok(cableSag(1.0) > cableSag(1.5));
    assert.ok(cableSag(IN_FIST) <= 0.32);
  });

  it("lays the ribbon behind the mic's head only while a swing asked for it, and remembers where the head is", () => {
    let at = 0;
    const moving: BoneWorld = (_unit, _bone, out) => {
      out.set(at, 1.3, 0);
      return true;
    };
    const kit = new RecordingKit();
    const ribbon = (): number => kit.emitted.filter((e) => e.pool === "halo:wave").length;
    for (let frame = 0; frame < 4; frame++) {
      at = frame * 0.2;
      micFrame(kit, 20 + frame * 0.016, 74, 0, 0, 0xff4f9a, moving);
    }
    assert.equal(ribbon(), 0);
    swingRibbon(74, 20.064, 0.1);
    for (let frame = 4; frame < 8; frame++) {
      at = frame * 0.2;
      micFrame(kit, 20 + frame * 0.016, 74, 0, 0, 0xff4f9a, moving);
    }
    assert.ok(ribbon() >= 3);
    assert.ok(Math.abs((micHeadOf(74, 20.12)?.x ?? 0) - 1.4) < 1e-9);
    assert.equal(micHeadOf(74, 21), null, "a mic not drawn for a while is not known");
  });

  it("moves a release to the mic's head and gives every cast gesture but the slide a ribbon", () => {
    const shape = castOf("line").shape;
    const unseen = { ...shape, unitId: 999 };
    assert.equal(atMic(unseen, 30), unseen, "a HALO whose mic was never drawn keeps the muzzle of the key press");
    micFrame(new RecordingKit(), 30, 75, 0, 0, 0xff4f9a, (_unit, _bone, out) => (out.set(2, 0.9, 1), true));
    const moved = atMic({ ...shape, unitId: 75 }, 30.01);
    assert.deepEqual([moved.mx, moved.mh, moved.my], [2, 0.9, 1]);
    assert.equal(GESTURE.move, null);
    assert.ok((GESTURE.cone?.[0] ?? 0) > (GESTURE.line?.[0] ?? 0), "the conductor's sweep runs on past the release");
  });

  it("turns a strip from one point to another", () => {
    const flat = spanOf({ x: 0, y: 1, z: 0 }, { x: 2, y: 1, z: 0 });
    assert.ok(Math.abs(flat.yaw - Math.PI / 2) < 1e-9 && Math.abs(flat.pitch) < 1e-9 && Math.abs(flat.length - 2) < 1e-9);
    const up = spanOf({ x: 0, y: 0, z: 0 }, { x: 0, y: 1, z: 1 });
    assert.ok(Math.abs(up.pitch - Math.PI / 4) < 1e-9 && Math.abs(up.yaw) < 1e-9);
  });

  it("refreshes a running Uplink channel in place", () => {
    const kit = new RecordingKit();
    const channel = { active: true, unitId: 7, figureId: "halo", teamColor: 0xff4f9a, enemy: false, own: true, x: 0, y: 0, totalSeconds: 4, remainingSeconds: 2, progress: 0.5, anticipation: 0, startedAt: 0 };
    HALO_KIT.uplinkChannel(kit, 10, channel, () => false, false);
    assert.ok(kit.emitted.length >= 3);
    for (const e of kit.emitted) assert.ok((e.cfg.tag ?? 0) > 0, `${e.pool} has no tag and would pile up`);
  });

  it("fills the bar ring with the channel and ends full", () => {
    assert.ok(liveBars(0) < 0.1);
    assert.ok(liveBars(0.5) > liveBars(0.25));
    assert.equal(liveBars(1), 1);
    assert.ok(uplinkMoteInterval(0.9, 0.5) < uplinkMoteInterval(0.9, 0));
    assert.ok(uplinkMoteInterval(0.9, 0) < uplinkMoteInterval(0.1, 0));
  });

  it("keeps an ultimate's per-target contact smaller than a line shot's", () => {
    assert.ok(hitLookFor("line", true).reach < hitLookFor("line", false).reach);
    assert.equal(hitLookFor("unknown", false).rings, 3);
  });

  it("aims a mesh's +Z along the direction", () => {
    const a = aimOf(0, 2);
    assert.ok(Math.abs(a.yaw) < 1e-9);
    assert.deepEqual([a.nx, a.ny], [1, -0]);
    assert.ok(Math.abs(aimOf(3, 0).yaw - Math.PI / 2) < 1e-9);
  });
});

describe("HALO's geometries", () => {
  const uvRange = (geo: THREE.BufferGeometry): [number, number, number, number] => {
    const uv = geo.getAttribute("uv");
    let u0 = Infinity;
    let u1 = -Infinity;
    let v0 = Infinity;
    let v1 = -Infinity;
    for (let i = 0; i < uv.count; i++) {
      u0 = Math.min(u0, uv.getX(i));
      u1 = Math.max(u1, uv.getX(i));
      v0 = Math.min(v0, uv.getY(i));
      v1 = Math.max(v1, uv.getY(i));
    }
    return [u0, u1, v0, v1];
  };

  it("builds bars whose UVs carry the bar index", () => {
    for (const [geo, count] of [
      [makeBarRingGeo(RING_BARS), RING_BARS],
      [makeBarRowGeo(ROW_BARS), ROW_BARS],
    ] as const) {
      assert.equal(geo.getAttribute("position").count, count * 4);
      const [u0, u1, v0, v1] = uvRange(geo);
      assert.equal(u0, 0);
      assert.ok(u1 < count && u1 > count - 1);
      assert.deepEqual([v0, v1], [0, 1]);
      geo.dispose();
    }
  });

  it("stands the bar ring on the unit circle and the row between -1 and 1", () => {
    const ring = makeBarRingGeo(RING_BARS);
    const p = ring.getAttribute("position");
    for (let i = 0; i < p.count; i++) assert.ok(Math.abs(Math.hypot(p.getX(i), p.getZ(i)) - 1) < 1e-6);
    const row = makeBarRowGeo(ROW_BARS);
    row.computeBoundingBox();
    assert.ok(Math.abs((row.boundingBox?.min.x ?? 0) + 1) < 1e-6);
    assert.ok(Math.abs((row.boundingBox?.max.x ?? 0) - 1) < 1e-6);
    ring.dispose();
    row.dispose();
  });

  it("runs strips and arcs from tail to tip in UV.x", () => {
    for (const geo of [makeStripGeo(), makeDiscQuadGeo(), makeArcBandGeo(Math.PI * 0.9, 0.86), makeAutographGeo()]) {
      const [u0, u1, v0, v1] = uvRange(geo);
      assert.deepEqual([u0, u1, v0, v1], [0, 1, 0, 1]);
      geo.dispose();
    }
    const arc = makeArcBandGeo(Math.PI, 0.5, 8);
    const p = arc.getAttribute("position");
    assert.ok(p.getX(0) < 0, "the tail is on the -X side");
    assert.ok(p.getX(p.count - 1) > 0, "the tip is on the +X side");
    arc.dispose();
  });

  it("writes the autograph as one line with a loop, inside its box", () => {
    let crossings = 0;
    let prev = autographPoint(0);
    for (let i = 1; i <= 200; i++) {
      const cur = autographPoint(i / 200);
      assert.ok(Math.abs(cur[0]) <= 1.1 && Math.abs(cur[1]) <= 0.9);
      // The pen turns back to the left after the loop, before the tail stroke.
      if (Math.sign(cur[0] - prev[0]) < 0 && i > 1 && autographPoint((i - 2) / 200)[0] <= prev[0]) crossings++;
      prev = cur;
    }
    assert.ok(crossings >= 1, `the pen turned back ${crossings} times`);
    assert.ok(autographPoint(0)[0] < -0.9 && autographPoint(1)[0] > 0.9, "from the hook on the left to the end of the tail on the right");
  });
});
