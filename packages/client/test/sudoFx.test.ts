import { describe, it } from "node:test";
import assert from "node:assert/strict";
import { FxLightPool, fxLightUniforms, MAX_FX_LIGHTS } from "../src/game/fxLights.ts";
import { CameraRig } from "../src/game/camera.ts";
import { DEFAULT_SETTINGS } from "../src/settings.ts";
import { basicAttackSyncFor } from "../src/game/basicAttackSync.ts";
import { SUDO_FX } from "../src/game/figureFx/sudo.ts";
import * as THREE from "three";
import { BodyMotion, MAX_BODY_SLIDE, MAX_BODY_TILT, pushEnvelope, pushPeakingIn } from "../src/game/sudoFx/bodyMotion.ts";
import type { BodyOffset } from "../src/game/sudoFx/bodyMotion.ts";
import { windupEaseIn } from "../src/game/castPredict.ts";
import { figureWindowUniforms, MAX_FIGURE_WINDOWS, updateFigureWindows } from "../src/game/sudoFx/figureWindow.ts";
import { makeColumnGeo, makeDashRibbonGeo, makeDomeGeo, makeGroundSealGeo, makeCornerBracketsGeo, makeDomeArcGeo, makeFanBladeGeo, makeHelixBeamGeo, makeLanceGeo, makeOverheadWhipGeo, makeSlashArcGeo, makeSpinnerRingGeo, makeSpiralRibbonGeo, makeStarburstSpikesGeo } from "../src/game/sudoFx/geometries.ts";

describe("FxLightPool (dynamic ability lighting)", () => {
  it("clamps active lights to MAX_FX_LIGHTS, respects priority and decays cleanly", () => {
    const pool = new FxLightPool();
    pool.clear();
    for (let i = 0; i < MAX_FX_LIGHTS + 4; i++) {
      pool.burst(10, i, 1, 0, 0xff4f9a, 4.0, 1.5, 0.4, 0.02, i === MAX_FX_LIGHTS + 3 ? 4 : 1);
    }
    pool.update(10.05, 1.0);
    assert.equal(fxLightUniforms.fxLightCount.value, MAX_FX_LIGHTS);
    // Highest-priority light (priority 4) must be sorted first!
    assert.equal(fxLightUniforms.fxLightPos.value[0].x, MAX_FX_LIGHTS + 3);
    assert.ok(fxLightUniforms.fxLightCol.value[0].w > 0.8);

    // Budget scaling reduces emitted light strength cleanly in 10-figure fights.
    const fullW = fxLightUniforms.fxLightCol.value[0].w;
    pool.update(10.05, 0.5);
    assert.ok(Math.abs(fxLightUniforms.fxLightCol.value[0].w - fullW * 0.5) < 1e-4);

    // All lights expire cleanly after life completes.
    pool.update(10.6, 1.0);
    assert.equal(fxLightUniforms.fxLightCount.value, 0);
    pool.clear();
  });

  it("updates tracked hold lights in place without growing slot count", () => {
    const pool = new FxLightPool();
    pool.clear();
    pool.hold(1.0, 4001, 10, 1.2, 20, 0xff4f9a, 5.0, 1.6, 0.1, 3);
    pool.hold(1.02, 4001, 11, 1.2, 20, 0xff4f9a, 5.0, 1.8, 0.1, 3);
    pool.update(1.03, 1.0);
    assert.equal(fxLightUniforms.fxLightCount.value, 1);
    assert.equal(fxLightUniforms.fxLightPos.value[0].x, 11);
    pool.clear();
  });
});

describe("CameraRig impulse & ultimate zoom pulse", () => {
  it("applies damped kick and ultimate zoom pulse only when enabled and restores exact position", () => {
    const rig = new CameraRig(16 / 9, 240, 60);
    rig.jumpTo(112, 28.7);
    const baseX = rig.camera.position.x;
    const baseY = rig.camera.position.y;
    const baseZ = rig.camera.position.z;

    rig.ultPulse(1000, 1.35, 6.2);
    // Disabled (screenShake off or reducedMotion on): zero camera displacement.
    rig.drawImpact(1080, 900, false);
    assert.equal(rig.camera.position.x, baseX);
    assert.equal(rig.camera.position.y, baseY);
    assert.equal(rig.camera.position.z, baseZ);

    // Enabled at peak dip (110 ms): pulls camera slightly closer cleanly.
    rig.drawImpact(1110, 900, true);
    assert.ok(rig.camera.position.y < baseY - 0.5, "expected subtle downward zoom dip on ultimate peak");

    // After 520 ms: settles completely back to exact focus with zero residual offset.
    rig.jumpTo(112, 28.7);
    rig.drawImpact(1550, 900, true);
    assert.equal(rig.camera.position.x, baseX);
    assert.equal(rig.camera.position.y, baseY);
    assert.equal(rig.camera.position.z, baseZ);
  });
});

describe("SUDO FX invariants, settings & 3D mesh geometries", () => {
  it("keeps SUDO basicAttackSync timing invariants intact and exposes ultimateCutIn setting", () => {
    assert.equal(DEFAULT_SETTINGS.ultimateCutIn, true);
    assert.equal(DEFAULT_SETTINGS.screenShake, true);
    const sync = basicAttackSyncFor("sudo");
    assert.ok(sync);
    assert.equal(sync.syncRanged, true);
    assert.equal(sync.syncMelee, true);
    assert.equal(sync.syncedArrival, true);
    assert.equal(SUDO_FX.id, "sudo");
    assert.equal(SUDO_FX.accentHex, 0xffb482);
  });

  it("constructs valid finite non-empty 3D VFX BufferGeometries", () => {
    const geos = [
      makeSlashArcGeo(),
      makeSpiralRibbonGeo(),
      makeSpinnerRingGeo(),
      makeDomeGeo(),
      makeColumnGeo(),
      makeGroundSealGeo(),
      makeDashRibbonGeo(),
      makeStarburstSpikesGeo(),
      makeHelixBeamGeo(),
      makeOverheadWhipGeo(),
      makeLanceGeo(),
      makeDomeArcGeo(),
      makeFanBladeGeo(),
      makeCornerBracketsGeo(),
    ];
    for (const g of geos) {
      const pos = g.getAttribute("position");
      const uv = g.getAttribute("uv");
      assert.ok(pos && pos.count > 0);
      assert.ok(uv && uv.count === pos.count);
      for (let i = 0; i < pos.array.length; i++) {
        assert.ok(Number.isFinite(pos.array[i]));
      }
      g.dispose();
    }
  });
});

describe("figure windows (figures stay visible through effects)", () => {
  const camera = new THREE.PerspectiveCamera(40, 16 / 9, 1, 400);
  camera.position.set(0, 20, 14);
  camera.lookAt(0, 0, 0);
  camera.updateMatrixWorld(true);

  it("projects a figure in view to a capsule from the feet up, and drops one outside the view", () => {
    updateFigureWindows(camera, [{ x: 0, z: 0, ring: 0.8 }, { x: 500, z: 0, ring: 0.8 }], 16 / 9);
    assert.equal(figureWindowUniforms.fxFigCount.value, 1);
    const seg = figureWindowUniforms.fxFigSeg.value[0];
    assert.ok(Math.abs(seg.x) < 0.05 && Math.abs(seg.y) < 0.1, "the feet of a figure at the look-at point lie mid-screen");
    assert.ok(seg.w > seg.y + 0.05, "the head end lies above the feet on screen");
    const ring = figureWindowUniforms.fxFigRing.value[0];
    assert.ok(ring.z * (16 / 9) > ring.w && ring.w > 0.01, "the team ring is an ellipse, wider than high from the match camera");
  });

  it("never hands the shaders more capsules than they loop over", () => {
    const crowd = Array.from({ length: MAX_FIGURE_WINDOWS + 6 }, (_, i) => ({ x: i * 0.3 - 2, z: 0, ring: 0.8 }));
    updateFigureWindows(camera, crowd, 16 / 9);
    assert.equal(figureWindowUniforms.fxFigCount.value, MAX_FIGURE_WINDOWS);
    updateFigureWindows(camera, [], 16 / 9);
    assert.equal(figureWindowUniforms.fxFigCount.value, 0);
  });
});

describe("body motion from the effect layer (lunge, recoil, hop)", () => {
  const offset: BodyOffset = { x: 0, z: 0, lift: 0, tiltX: 0, tiltZ: 0 };

  it("moves a body along the push, peaks early and returns exactly to its unit", () => {
    const motion = new BodyMotion();
    motion.push(7, 10, { dirX: 3, dirZ: 0, slide: 0.3, tilt: 0.2, lift: 0.1, life: 0.4, attack: 0.25 });
    assert.equal(motion.sample(7, 9.99, offset), false, "nothing before it starts");
    assert.equal(motion.sample(7, 10.1, offset), true);
    assert.ok(Math.abs(offset.x - 0.3) < 1e-6 && offset.z === 0, "at the peak the slide is the full amount along the direction");
    assert.ok(Math.abs(offset.tiltX - 0.2) < 1e-6 && Math.abs(offset.lift - 0.1) < 1e-6);
    motion.sample(7, 10.3, offset);
    assert.ok(offset.x > 0 && offset.x < 0.1, "easing back");
    assert.equal(motion.sample(7, 10.4, offset), false);
    assert.deepEqual(offset, { x: 0, z: 0, lift: 0, tiltX: 0, tiltZ: 0 });
    assert.equal(motion.sample(8, 10.1, offset), false, "another unit is not moved");
  });

  it("times a wind-up step so that the body is furthest out on the hit", () => {
    const motion = new BodyMotion();
    motion.push(4, 20, pushPeakingIn(0.085, 0.24, { dirX: 0, dirZ: 2, slide: 0.3 }));
    motion.sample(4, 20.085, offset);
    assert.ok(Math.abs(offset.z - 0.3) < 1e-6, "full step at the hit");
    motion.sample(4, 20.06, offset);
    const before = offset.z;
    motion.sample(4, 20.12, offset);
    assert.ok(before < 0.3 && offset.z < 0.3, "smaller on both sides of the hit");
    assert.equal(motion.sample(4, 20.33, offset), false, "back at the unit after the return");
  });

  it("caps overlapping pushes, so a body never leaves its unit by more than the limit", () => {
    const motion = new BodyMotion();
    for (let i = 0; i < 6; i++) motion.push(3, 5, { dirX: 0, dirZ: 1, slide: 0.4, tilt: 0.3, life: 0.4, attack: 0.25 });
    motion.sample(3, 5.1, offset);
    assert.ok(Math.abs(Math.hypot(offset.x, offset.z) - MAX_BODY_SLIDE) < 1e-6);
    assert.ok(Math.abs(Math.hypot(offset.tiltX, offset.tiltZ) - MAX_BODY_TILT) < 1e-6);
  });

  it("has an envelope that is zero at both ends and one at the peak", () => {
    assert.equal(pushEnvelope(0, 0.4, 0.25), 0);
    assert.equal(pushEnvelope(0.4, 0.4, 0.25), 0);
    assert.ok(Math.abs(pushEnvelope(0.1, 0.4, 0.25) - 1) < 1e-9);
  });
});

describe("wind-up telegraphs ease in", () => {
  it("starts at half strength, reaches full strength after a third of the wind-up and stays there", () => {
    assert.equal(windupEaseIn(0), 0.5);
    assert.ok(windupEaseIn(0.15) > 0.5 && windupEaseIn(0.15) < 1);
    assert.equal(windupEaseIn(0.33), 1);
    assert.equal(windupEaseIn(1), 1);
  });
});
