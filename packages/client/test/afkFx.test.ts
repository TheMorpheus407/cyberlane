import assert from "node:assert/strict";
import { readFileSync } from "node:fs";
import { test } from "node:test";
import { fileURLToPath } from "node:url";
import table from "../../../art/models/operatives/operatives_table.json" with { type: "json" };
import { basicAttackSyncFor, hidesMeleeBolt } from "../src/game/basicAttackSync.ts";
import { AFK_FX } from "../src/game/figureFx/afk.ts";
import { AFK_KIT } from "../src/game/afkFx/afkKit.ts";
import { aimOf, lineBetween } from "../src/game/afkFx/palette.ts";
import { makeKeycapGeo, makePlateGeo, makeRailGeo } from "../src/game/afkFx/shapes.ts";
import { AFK_MELEE_HIT_MARKER, AFK_RANGED_FIRE_MARKER, AFK_WINDUP_LEAD_MELEE, AFK_WINDUP_LEAD_RANGED } from "../src/game/afkFx/attackSync.ts";
import { heroFxKitOf } from "../src/game/heroFx/registry.ts";

interface ClipFile {
  duration: number;
  markers: Record<string, number>;
  rotations: Record<string, number[][]>;
}

function clip(name: string): ClipFile {
  const path = fileURLToPath(new URL(`../../../art/models/operatives/afk/clips/${name}.json`, import.meta.url));
  return JSON.parse(readFileSync(path, "utf8")) as ClipFile;
}

test("AFK's attack clips strike at the times the client syncs them to", () => {
  for (const name of ["attack_ranged", "attack_ranged_2", "attack_ranged_3"]) {
    assert.equal(clip(name).markers.fire, AFK_RANGED_FIRE_MARKER, name);
  }
  for (const name of ["attack_melee", "attack_melee_2"]) {
    assert.equal(clip(name).markers.hit, AFK_MELEE_HIT_MARKER, name);
  }
  const sync = basicAttackSyncFor("afk");
  assert.ok(sync);
  assert.equal(sync.attackMarkers?.attack_ranged, AFK_RANGED_FIRE_MARKER);
  assert.equal(sync.attackMarkers?.attack_melee, AFK_MELEE_HIT_MARKER);
  // the wind-up the client shows lies inside the clip's lead-in
  assert.ok(AFK_WINDUP_LEAD_RANGED < AFK_RANGED_FIRE_MARKER);
  assert.ok(AFK_WINDUP_LEAD_MELEE < AFK_MELEE_HIT_MARKER);
  assert.equal(hidesMeleeBolt("afk"), true);
});

test("AFK's cast clips move both manipulator arms and keep the shared marker times", () => {
  const clips = table.clips as Record<string, { duration: number; markers: Record<string, number | number[]> }>;
  for (const name of ["cast_line", "cast_cone", "cast_point", "cast_target", "cast_self"]) {
    const c = clip(name);
    assert.equal(c.markers.cast, clips[name].markers.cast, name);
    // one joint per manipulator arm: the two end joints of the head chain that Meshy's skeleton delivers
    for (const joint of ["head_end", "headfront"]) {
      assert.ok(c.rotations[joint], `${name} ${joint}`);
    }
  }
});

test("the emitter's lens and the screen's face are sockets of the figure and the muzzle of his effects", () => {
  const sockets = (table.figures as Record<string, { sockets: Record<string, number[]> }>).afk.sockets;
  assert.ok(sockets.socket_muzzle);
  assert.ok(sockets.socket_screen);
  // gun over his right shoulder (-x), screen over his left, both above his shoulders and in front of him
  assert.ok(sockets.socket_muzzle[0] < 0 && sockets.socket_screen[0] > 0);
  assert.ok(sockets.socket_muzzle[1] > 1.6 && sockets.socket_muzzle[2] > 0);
  assert.equal(AFK_FX.muzzle.bone, "socket_muzzle");
  assert.equal(AFK_KIT.prepBone, "socket_muzzle");
});

test("AFK's kit is registered and brings its four pools", () => {
  assert.equal(heroFxKitOf("afk"), AFK_KIT);
  assert.deepEqual(Object.keys(AFK_KIT.pools).sort(), ["afkKeycaps", "afkPixels", "afkPlates", "afkRails"]);
  for (const spec of Object.values(AFK_KIT.pools)) {
    assert.ok(spec.count >= 12);
    assert.ok(spec.fragment.includes("gl_FragColor"));
  }
});

test("AFK's effect meshes: plate, rail and keycap", () => {
  const plate = makePlateGeo();
  assert.equal(plate.getAttribute("position").count, 4);
  const rail = makeRailGeo();
  rail.computeBoundingBox();
  assert.deepEqual([rail.boundingBox?.min.z, rail.boundingBox?.max.z], [0, 1]);
  const keycap = makeKeycapGeo();
  // four sides and a top; the top is the last quad so it is drawn over the sides
  assert.equal(keycap.getAttribute("position").count, 20);
  const uv = keycap.getAttribute("uv");
  assert.ok(uv.getX(0) >= 2 && uv.getX(19) <= 1);
});

test("aim and line helpers", () => {
  const a = aimOf(0, 3);
  assert.deepEqual([a.ux, a.uy, a.nx, a.ny, a.yaw], [0, 1, 1, -0, 0]);
  const up = lineBetween(0, 0, 0, 0, 2, 0);
  assert.ok(Math.abs(up.rx + Math.PI / 2) < 1e-9 && Math.abs(up.length - 2) < 1e-9);
  const flat = lineBetween(1, 1, 1, 4, 1, 5);
  assert.ok(Math.abs(flat.length - 5) < 1e-9 && Math.abs(flat.rx) < 1e-9 && Math.abs(flat.ry - Math.atan2(3, 4)) < 1e-9);
});

test("AFK walks forwards: in his run the planted foot moves backwards under him", () => {
  const run = clip("run") as ClipFile & { hips: number[][]; fps: number };
  const skeleton = JSON.parse(readFileSync(fileURLToPath(new URL("../../../art/models/operatives/afk/afk_skeleton.json", import.meta.url)), "utf8")) as {
    bones: { name: string; parent: string | null; rest: number[] }[];
  };
  const rest = new Map(skeleton.bones.map((b) => [b.name, b]));
  const frames = run.hips.length;
  // forward kinematics of one leg: rotate each bone's offset by its ancestors' rotations
  const mul = (a: number[], b: number[]): number[] => [
    a[3] * b[0] + a[0] * b[3] + a[1] * b[2] - a[2] * b[1],
    a[3] * b[1] - a[0] * b[2] + a[1] * b[3] + a[2] * b[0],
    a[3] * b[2] + a[0] * b[1] - a[1] * b[0] + a[2] * b[3],
    a[3] * b[3] - a[0] * b[0] - a[1] * b[1] - a[2] * b[2],
  ];
  const rot = (q: number[], v: number[]): number[] => {
    const [x, y, z, w] = q;
    const tx = 2 * (y * v[2] - z * v[1]);
    const ty = 2 * (z * v[0] - x * v[2]);
    const tz = 2 * (x * v[1] - y * v[0]);
    return [v[0] + w * tx + y * tz - z * ty, v[1] + w * ty + z * tx - x * tz, v[2] + w * tz + x * ty - y * tx];
  };
  const footAt = (f: number): { y: number; z: number } => {
    let q = mul(run.rotations.root[f], run.rotations.hips[f]);
    let p = [0, 0, 0];
    for (const bone of ["leftUpperLeg", "leftLowerLeg", "leftFoot"]) {
      const b = rest.get(bone)!;
      const parent = rest.get(b.parent!)!;
      const off = rot(q, [b.rest[0] - parent.rest[0], b.rest[1] - parent.rest[1], b.rest[2] - parent.rest[2]]);
      p = [p[0] + off[0], p[1] + off[1], p[2] + off[2]];
      q = mul(q, run.rotations[bone][f]);
    }
    return { y: p[1], z: p[2] };
  };
  const feet = Array.from({ length: frames }, (_, f) => footAt(f));
  const low = [...feet].map((p) => p.y).sort((a, b) => a - b)[Math.floor(frames * 0.35)];
  let sum = 0;
  let n = 0;
  for (let f = 1; f < frames; f++) {
    if (feet[f].y < low && feet[f - 1].y < low) {
      sum += feet[f].z - feet[f - 1].z;
      n++;
    }
  }
  assert.ok(n > 3 && sum / n < 0, "the planted foot moves backwards relative to the hips");
});
