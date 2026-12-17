import assert from "node:assert/strict";
import { readFileSync } from "node:fs";
import { describe, it } from "node:test";
import { heroRenderConfigFor, resolveHeroPartStyle } from "../src/game/heroRenderConfig.ts";

interface GlbJson {
  meshes: { name: string }[];
  materials: { name: string; emissiveTexture?: unknown }[];
  nodes: { name: string }[];
  animations: { name: string }[];
}

function glbJson(path: string): GlbJson {
  const data = readFileSync(new URL(path, import.meta.url));
  const length = data.readUInt32LE(12);
  return JSON.parse(data.subarray(20, 20 + length).toString("utf8")) as GlbJson;
}

describe("HUSH's hero rendering", () => {
  const hush = heroRenderConfigFor("hush");
  const glb = glbJson("../../../art/models/operatives/hush/hush.glb");

  it("is opted in with a ramp and no face or hair maps (his head is a mask and a shaved skull)", () => {
    assert.ok(hush);
    assert.equal(hush.maps.ramp, "ramp");
    assert.equal(hush.maps.faceData, undefined);
    assert.equal(hush.maps.hairShift, undefined);
    assert.equal(hush.preferStage3d, false);
  });

  it("gives every material of the installed model its own style, none falling through by accident", () => {
    assert.ok(hush);
    const named = glb.materials.map((m) => m.name).filter((name) => name !== "hush_cloth");
    for (const name of named) {
      assert.ok(hush.parts.some((rule) => rule.match.test(` ${name}`)), `${name} has no part rule`);
    }
    assert.equal(resolveHeroPartStyle(hush, "trousers", "hush_cloth"), hush.defaultPart);
  });

  it("separates the metal forearms from the matte coat and lifts the black parts off the lane", () => {
    assert.ok(hush);
    const coat = resolveHeroPartStyle(hush, "coat", "hush_coat");
    const forearm = resolveHeroPartStyle(hush, "forearms", "hush_forearm");
    const trousers = resolveHeroPartStyle(hush, "trousers", "hush_cloth");
    assert.ok(forearm.specStrength > coat.specStrength * 5);
    assert.ok(forearm.metalness > 0.4);
    assert.ok((trousers.matchLift ?? 0) > (coat.matchLift ?? 0));
  });

  it("ships the team lights on the lens bar and on the emitter, and the joints his effects attach to", () => {
    const lit = glb.materials.filter((m) => m.emissiveTexture).map((m) => m.name).sort();
    assert.deepEqual(lit, ["hush_forearm", "hush_respirator"]);
    const joints = new Set(glb.nodes.map((n) => n.name));
    for (const name of ["socket_emitter", "socket_hand_r", "socket_hand_l", "socket_head_top", "socket_ground", "socket_back"]) {
      assert.ok(joints.has(name), `${name} is missing`);
    }
    assert.equal(glb.animations.length, 22);
  });
});
