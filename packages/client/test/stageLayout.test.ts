import { describe, it } from "node:test";
import assert from "node:assert/strict";
import { DECK_HEIGHT, DECK_PAD_U, DECK_PAD_V, DECK_WIDTH, stageFrame, stageMode, stageSurfaceOf } from "../src/menu/stageLayout.ts";
import { evaluateStagePose } from "../src/menu/stagePoses.ts";

describe("stageLayout", () => {
  it("infers stage surface from container classes", () => {
    assert.equal(stageSurfaceOf({ contains: (c) => c === "character-stage" }), "shop");
    assert.equal(stageSurfaceOf({ contains: (c) => c === "figure-scene" }), "room");
    assert.equal(stageSurfaceOf({ contains: (c) => c === "result-stage" }), "result");
  });

  it("uses stage image by default and enables 3d only when stage3d is on and a close model exists", () => {
    assert.equal(stageMode("shop", true), "art");
    assert.equal(stageMode("room", true), "art");
    assert.equal(stageMode("result", true), "art");
    assert.equal(stageMode("shop", true, false), "art");
    assert.equal(stageMode("shop", false, true), "art");
    assert.equal(stageMode("shop", true, true), "3d");
    assert.equal(stageMode("room", true, true), "3d");
    assert.equal(stageMode("result", true, true), "3d");
  });

  it("locks the figure feet onto the glowing deck pad in portrait shop cards", () => {
    const w = 390;
    const h = 710;
    const f = stageFrame("shop", w, h, 1.7, "sudo");
    const scale = Math.max(w / DECK_WIDTH, h / DECK_HEIGHT);
    const dispW = DECK_WIDTH * scale;
    const dispH = DECK_HEIGHT * scale;
    const offX = (w - dispW) * (f.objectPosX / 100);
    const offY = (h - dispH) * (f.objectPosY / 100);
    const padScreenX = (offX + DECK_PAD_U * dispW) / w;
    const padScreenY = (offY + DECK_PAD_V * dispH) / h;

    assert.ok(Math.abs(f.footX - padScreenX) < 1e-4, `footX ${f.footX} should match pad ${padScreenX}`);
    assert.ok(Math.abs(f.footY - padScreenY) < 1e-4, `footY ${f.footY} should match pad ${padScreenY}`);
    assert.ok(Math.abs(f.footX - 0.5) < 0.03, `shop figure should center near 0.5, got ${f.footX}`);
    assert.ok(f.footY - f.heightFrac >= 0.1, "head must stay clear of top title");
  });

  it("places the figure on the left deck pad in 16:9 result screens, clear of the right panel", () => {
    const f = stageFrame("result", 1600, 900, 2.2, "hush");
    assert.ok(Math.abs(f.footX - DECK_PAD_U) < 0.01, `expected footX near ${DECK_PAD_U}, got ${f.footX}`);
    assert.ok(f.viewOffsetX > 350, `expected positive lens shift to place figure left, got ${f.viewOffsetX}`);
    assert.ok(f.footY - f.heightFrac >= 0.08, "tall figure crown must stay inside result frame");
  });

  it("scales taller figures higher on screen while keeping them framed", () => {
    const sudo = stageFrame("shop", 400, 720, 1.7, "sudo");
    const hush = stageFrame("shop", 400, 720, 2.2, "hush");
    assert.ok(hush.heightFrac > sudo.heightFrac, "HUSH (2.2m) should frame taller than SUDO (1.7m)");
    assert.ok(hush.distance > sudo.distance, "camera backs up slightly for taller HUSH");
  });

  it("evaluates animated character-specific stage poses for SUDO and HUSH", () => {
    const s0 = evaluateStagePose("sudo", 0);
    const s1 = evaluateStagePose("sudo", 1.1);
    assert.ok(s0 && s1, "SUDO stage pose must exist");
    assert.equal(s0.tailCurve?.length, 16, "SUDO tail curve must cover 16 tail bones");
    assert.notDeepEqual(s0.bones.chest, s1.bones.chest, "breathing motion must animate chest");
    const h0 = evaluateStagePose("hush", 0);
    assert.ok(h0 && h0.bones.leftLowerArm, "HUSH stage pose must exist with left arm vigil gesture");
  });
});
