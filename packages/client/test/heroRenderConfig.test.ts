import { describe, it } from "node:test";
import assert from "node:assert/strict";
import * as THREE from "three";
import { applyFigureLighting, createStageFigureLighting } from "../src/game/figureLighting.ts";
import { resolveHeroFaceSlot } from "../src/game/figureShader.ts";
import { heroRenderConfigFor, resolveHeroPartStyle } from "../src/game/heroRenderConfig.ts";

describe("heroRenderConfig & figureLighting", () => {
  it("opts in SUDO while leaving figures without an entry on the default path", () => {
    const sudo = heroRenderConfigFor("sudo");
    assert.ok(sudo, "SUDO must be opted in");
    assert.equal(sudo.maps.ramp, "ramp");
    assert.equal(sudo.maps.faceData, "face_data");
    assert.equal(sudo.maps.hairShift, "hair_shift");
    assert.equal(sudo.preferStage3d, false);

    const mvp = heroRenderConfigFor("mvp");
    assert.ok(mvp, "MVP must be opted in");
    assert.equal(mvp.maps.ramp, "ramp");
    assert.equal(resolveHeroPartStyle(mvp, "mvp_figure", "mvp_figure").rampRow, 5);
    assert.equal(resolveHeroPartStyle(mvp, "mvp_figure", "mvp_figure").outerSilhouetteOnly, true);
    assert.equal(resolveHeroPartStyle(mvp, "key", "mvp_key").rampRow, 6);

    for (const other of ["oma", "flux", "null", "echo"]) {
      assert.equal(heroRenderConfigFor(other), null, `${other} must stay untouched until opted in`);
    }
  });

  it("gives OPAL her own materials: no face-shadow or hair map, an open face oval, glossier crest than cloth", () => {
    const opal = heroRenderConfigFor("opal");
    assert.ok(opal, "OPAL must be opted in");
    assert.deepEqual(opal.maps, { ramp: "ramp" });
    assert.equal(opal.preferStage3d, false);
    const face = resolveHeroPartStyle(opal, "body", "opal_face");
    assert.equal(face.isFace, true);
    assert.equal(face.matchOutlineWidth, 0);
    const crest = resolveHeroPartStyle(opal, "crest", "opal_crest");
    const trousers = resolveHeroPartStyle(opal, "body", "opal_body");
    const porcelain = resolveHeroPartStyle(opal, "body", "opal_head_hand");
    assert.equal(crest.rampRow, 2);
    assert.equal(trousers.rampRow, 4);
    assert.equal(porcelain.isSkin, true);
    assert.ok(crest.specStrength > trousers.specStrength);
    assert.equal(resolveHeroPartStyle(opal, "boot_r", "opal_boot").rampRow, 5);
    assert.equal(resolveHeroPartStyle(opal, "atomiser", "opal_atomiser").rampRow, 6);
  });

  it("resolves material-true styles and disables interior hair outlines for SUDO", () => {
    const sudo = heroRenderConfigFor("sudo")!;
    const face = resolveHeroPartStyle(sudo, "body", "sudo_face");
    assert.equal(face.isFace, true);
    assert.equal(face.outlineWidth, 0);

    const hair = resolveHeroPartStyle(sudo, "hair_cap", "sudo_hair");
    assert.equal(hair.isHair, true);
    assert.equal(hair.outerSilhouetteOnly, true);

    const hoodie = resolveHeroPartStyle(sudo, "hoodie", "sudo_hoodie");
    const headset = resolveHeroPartStyle(sudo, "headset", "sudo_headset");
    const spinner = resolveHeroPartStyle(sudo, "spinner", "sudo_spinner");
    assert.ok(headset.specStrength > hoodie.specStrength * 5, "glossy headset must separate strongly from matte hoodie");
    assert.ok(spinner.metalness > hoodie.metalness, "metallic tail emitter must separate from matte cloth");
  });

  it("allows external lighting passes to patch figure lighting uniforms cleanly", () => {
    const lit = createStageFigureLighting();
    const beforeSky = lit.ambientSky.value.clone();
    applyFigureLighting(lit, {
      keyDir: [0, 1, 0],
      rimIntensity: 0.65,
      emissiveGain: 1.9,
      keyColor: "#ffe8cc",
    });
    assert.ok(lit.keyDir.value.distanceTo(new THREE.Vector3(0, 1, 0)) < 1e-5);
    assert.equal(lit.rimIntensity.value, 0.65);
    assert.equal(lit.emissiveGain.value, 1.9);
    assert.equal(lit.ambientSky.value.getHex(), beforeSky.getHex(), "unspecified fields stay intact");
  });

  it("maps 6-slot grid3x2 and legacy quad2x2 face expressions cleanly", () => {
    const grin = resolveHeroFaceSlot("grin", "grid3x2");
    assert.deepEqual(grin.scale, [1 / 3, 0.5]);
    assert.deepEqual(grin.offset, [0, 0]);
    assert.equal(grin.eyesOpen, true);

    const neutral = resolveHeroFaceSlot("neutral", "grid3x2");
    assert.ok(Math.abs(neutral.offset[0] - 1 / 3) < 1e-6);
    assert.equal(neutral.offset[1], 0);
    assert.equal(neutral.eyesOpen, true);

    const blink = resolveHeroFaceSlot("blink", "grid3x2");
    assert.deepEqual(blink.offset, [0, 0.5]);
    assert.equal(blink.eyesOpen, false);

    const hit = resolveHeroFaceSlot("hit", "grid3x2");
    assert.ok(Math.abs(hit.offset[0] - 1 / 3) < 1e-6);
    assert.equal(hit.offset[1], 0.5);
    assert.equal(hit.eyesOpen, true);

    const legacy = resolveHeroFaceSlot("effort", "quad2x2");
    assert.deepEqual(legacy.scale, [1, 1]);
    assert.deepEqual(legacy.offset, [0.5, 0]);
    assert.equal(legacy.eyesOpen, true);
  });
});
