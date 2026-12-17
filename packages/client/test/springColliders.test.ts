import { describe, it } from "node:test";
import assert from "node:assert/strict";
import { readFileSync } from "node:fs";
import { CLIPS, withClipDurations, type ClipTable } from "../src/game/figureAnim.ts";
import { chainColliderSpecs, type ColliderSpec } from "../src/game/springColliders.ts";

const SPHERES: ColliderSpec[] = [
  ["hips", [0, 0, 0], 0.13],
  ["leftUpperLeg", [0, -0.14, 0], 0.086],
  ["rightUpperLeg", [0, -0.14, 0], 0.086],
  ["head", [0, 0.1, 0], 0.14],
];

interface TableFile {
  clips: ClipTable;
  figures: Record<string, {
    springChains: Record<string, { bones: string[]; colliderBones?: string[]; followAnimatedPath?: boolean }>;
    colliders: ColliderSpec[];
    helpers?: string[];
    clipDurations?: Partial<Record<(typeof CLIPS)[number], number>>;
  }>;
}

const table = JSON.parse(readFileSync(new URL("../../../art/models/operatives/operatives_table.json", import.meta.url), "utf8")) as TableFile;

describe("spring chain colliders", () => {
  it("gives a chain the spheres it names, hair none, everything else all", () => {
    assert.deepEqual(chainColliderSpecs("skirt_f", ["leftUpperLeg", "rightUpperLeg"], SPHERES).map((c) => c[0]), ["leftUpperLeg", "rightUpperLeg"]);
    assert.deepEqual(chainColliderSpecs("lanyard", [], SPHERES), []);
    assert.deepEqual(chainColliderSpecs("hair_l", undefined, SPHERES), []);
    assert.equal(chainColliderSpecs("tail", undefined, SPHERES).length, SPHERES.length);
  });

  it("keeps SUDO's skirt panels off her thighs only and her tail on its authored path", () => {
    const sudo = table.figures.sudo;
    const sphereBones = new Set(sudo.colliders.map((c) => c[0]));
    for (const [name, chain] of Object.entries(sudo.springChains)) {
      assert.ok(chain.bones.length >= 2, `${name} needs a bone and its end marker`);
      for (const bone of chain.colliderBones ?? []) assert.ok(sphereBones.has(bone), `${name} names a sphere on ${bone}`);
      if (name.startsWith("skirt")) assert.deepEqual(chain.colliderBones, ["leftUpperLeg", "rightUpperLeg"]);
    }
    assert.equal(sudo.springChains.tail.followAnimatedPath, true);
    assert.equal(sudo.springChains.tail.bones.length, 17, "sixteen tail bones and the end the effects sample");
    for (const helper of sudo.helpers ?? []) assert.ok(helper.endsWith("Half"), `${helper} follows the joint it is named after`);
  });
});

describe("per-figure clip lengths", () => {
  it("replaces only the lengths a figure names and leaves the shared table untouched", () => {
    const own = withClipDurations(table.clips, { idle: 5.6 });
    assert.equal(own.idle.duration, 5.6);
    assert.equal(own.idle.loop, table.clips.idle.loop);
    assert.equal(own.run, table.clips.run);
    assert.notEqual(table.clips.idle.duration, 5.6);
    assert.equal(withClipDurations(table.clips, undefined), table.clips);
  });

  it("lets SUDO's idle run its authored length", () => {
    assert.ok((table.figures.sudo.clipDurations?.idle ?? 0) > table.clips.idle.duration);
  });
});
