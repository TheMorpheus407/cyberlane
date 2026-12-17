// Drones and neutrals as instanced models (src/game/unitModels.ts through the unit layer): which model each unit
// gets, team light colours, one instance per unit in view and none for units outside it, the clip rows written per
// instance (move by speed, attack on the event, death after the unit left), and the frame row of a clip time.
// A world file that cannot be loaded leaves placeholders and the graybox, says so once, and is not fetched again.
import assert from "node:assert/strict";
import { test } from "node:test";
import * as THREE from "three";
import type { EntityView, MapData } from "@cyberlane/protocol";
import balance from "../../../content/balance.json" with { type: "json" };
import district from "../../../content/maps/district.json" with { type: "json" };
import unitTable from "../../../art/models/units_table.json" with { type: "json" };
import { TEAM_COLOR } from "../src/game/colors.ts";
import type { UnitEntry, UnitTemplate } from "../src/game/unitModels.ts";
import { BAKE_FPS, rowOf, UnitModelLayer } from "../src/game/unitModels.ts";
import { NEUTRAL_LED, UnitLayer } from "../src/game/units.ts";
import { neededFor, WorldLibrary } from "../src/game/worldLibrary.ts";
import { kitPart } from "../src/game/worldView.ts";
import type { KitLibrary, KitTemplate } from "../src/game/worldView.ts";

const T = unitTable as unknown as Record<string, UnitEntry>;

/** A baked template without a GPU: one triangle on bone 0, rows laid out as bakeUnit lays them out. */
function fakeTemplate(name: string): UnitTemplate {
  const entry = T[name];
  const geo = new THREE.BufferGeometry();
  geo.setAttribute("position", new THREE.BufferAttribute(new Float32Array([0, 0, 0, 1, 0, 0, 0, 1, 0]), 3));
  geo.setAttribute("uv", new THREE.BufferAttribute(new Float32Array(6), 2));
  geo.setAttribute("toonNormal", new THREE.BufferAttribute(new Float32Array(9), 3));
  geo.setAttribute("outlineNormal", new THREE.BufferAttribute(new Float32Array(9), 3));
  geo.setAttribute("boneIdx", new THREE.BufferAttribute(new Float32Array(3), 1));
  geo.setIndex([0, 1, 2]);
  const rows: UnitTemplate["rows"] = {};
  let start = 0;
  for (const [clip, c] of Object.entries(entry.clips)) {
    const frames = Math.max(2, Math.ceil(c.duration * BAKE_FPS) + 1);
    rows[clip] = { start, frames, duration: c.duration, loop: c.loop };
    start += frames;
  }
  const tex = new THREE.DataTexture(new Float32Array(12 * start), 3, start, THREE.RGBAFormat, THREE.FloatType);
  const px = new THREE.DataTexture(new Uint8Array(4), 1, 1);
  return { name, entry, near: geo, far: geo, boneTex: tex, bones: 1, rows, base: px, led: px, triangles: { near: 1, far: 1 }, blended: 0 };
}

function unit(id: number, kind: EntityView["kind"], subtype: string, team: EntityView["team"], x: number, y: number): EntityView {
  return { id, kind, subtype, team, x, y, radius: 0.4, integrity: 100, maxIntegrity: 100, seat: -1, lane: null, targetId: null, sourceId: null, inert: false, buffs: [], expiresIn: 0, detects: false, attackCharge: 0, shield: 0, moveSpeed: 3.5, effects: [], disabled: false, rooted: false, casting: null, vx: 0, vy: 0, rangeLeft: 0, program: null, vision: 0, hidden: false };
}

test("rowOf: loops wrap, one-shot clips stop at their last frame, fractions between frames", () => {
  const t = fakeTemplate("drone_melee");
  const move = t.rows.move;
  assert.equal(rowOf(t, "move", 0), move.start);
  assert.equal(rowOf(t, "move", 0.5 / BAKE_FPS), move.start + 0.5);
  assert.ok(Math.abs(rowOf(t, "move", move.duration + 0.1) - (move.start + 0.1 * BAKE_FPS)) < 1e-6, "a loop wraps");
  const death = t.rows.death;
  assert.equal(rowOf(t, "death", 99), death.start + death.frames - 1, "a one-shot holds its last frame");
});

test("units in view are one instance each in their model's batch, with their team's light; units outside are skipped", () => {
  const scene = new THREE.Scene();
  const layer = new UnitModelLayer(scene, true);
  const templates = new Map(["drone_melee", "drone_ranged", "drone_siege", "scrap_hound"].map((n) => [n, fakeTemplate(n)]));
  const units = new UnitLayer(scene, balance as never, { layer, template: (n) => templates.get(n) ?? null, period: () => 1, muzzle: () => null });
  const cam = new THREE.PerspectiveCamera(40, 16 / 9, 1, 400);
  cam.position.set(50, 20.7, 64);
  cam.lookAt(50, 0, 50);
  cam.updateMatrixWorld();
  const frustum = new THREE.Frustum().setFromProjectionMatrix(new THREE.Matrix4().multiplyMatrices(cam.projectionMatrix, cam.matrixWorldInverse));
  const list = [
    unit(1, "drone", "melee", "A", 48, 50),
    unit(2, "drone", "melee", "B", 52, 50),
    unit(3, "drone", "ranged", "A", 47, 51),
    unit(4, "drone", "siege", "B", 53, 51),
    unit(5, "neutral", "strays", "N", 50, 46),
    unit(6, "neutral", "hounds", "N", 49, 45),
    unit(7, "drone", "melee", "A", 150, 120), // far outside the view
  ].map((e) => ({ e, x: e.x, y: e.y, dx: 0, dy: 0 }));
  units.sync(list, -1, 1 / 60, 10, frustum);
  const melee = layer.instances("drone_melee");
  // Two melee Drones and the Strays (decommissioned melee Drones) in view; the one far away is skipped.
  assert.equal(melee.count, 3);
  assert.equal(layer.frame.skipped, 1);
  assert.equal(layer.instances("drone_ranged").count, 1);
  assert.equal(layer.instances("drone_siege").count, 1);
  assert.equal(layer.instances("scrap_hound").count, 1);
  const colours = [0, 1, 2].map((i) => new THREE.Color(melee.team[i * 4], melee.team[i * 4 + 1], melee.team[i * 4 + 2]).getHex());
  assert.deepEqual(colours.sort(), [TEAM_COLOR.A, TEAM_COLOR.B, NEUTRAL_LED].sort());
  // Positions as drawn.
  assert.deepEqual([melee.pose[0], melee.pose[1]], [48, 50]);
  // Every placeholder body is hidden while its model draws it.
  for (const id of [1, 2, 3, 4, 5, 6]) assert.equal(units.visuals.get(id)?.body.visible, false);
  // The graybox switch draws the placeholders again.
  units.graybox = true;
  units.sync(list, -1, 1 / 60, 10.02, frustum);
  assert.equal(layer.instances("drone_melee").count, 0);
  assert.equal(units.visuals.get(1)?.body.visible, true);
  units.dispose();
  layer.dispose();
});

test("clips per instance: move rows while walking, the attack row at its hit on the event, death after the unit left", () => {
  const scene = new THREE.Scene();
  const layer = new UnitModelLayer(scene, false);
  const tpl = fakeTemplate("drone_ranged");
  const units = new UnitLayer(scene, balance as never, { layer, template: () => tpl, period: () => 1, muzzle: () => null });
  const e = unit(1, "drone", "ranged", "A", 10, 10);
  const rowsOf = (): number => layer.instances("drone_ranged").anim[0];
  const inRange = (r: number, clip: string): boolean => r >= tpl.rows[clip].start && r <= tpl.rows[clip].start + tpl.rows[clip].frames - 1;
  units.sync([{ e, x: 10, y: 10, dx: 0, dy: 0 }], -1, 1 / 60, 1);
  assert.ok(inRange(rowsOf(), "idle"));
  // Walking at 3.5 m/s.
  for (let i = 1; i <= 20; i++) units.sync([{ e, x: 10 + (3.5 * i) / 60, y: 10, dx: 1, dy: 0 }], -1, 1 / 60, 1 + i / 60);
  assert.ok(inRange(rowsOf(), "move"));
  // Standing, the shot leaves now: the attack row at the clip's hit.
  units.sync([{ e, x: 11.2, y: 10, dx: 0, dy: 0 }], -1, 1 / 60, 2);
  units.sync([{ e, x: 11.2, y: 10, dx: 0, dy: 0 }], -1, 1 / 60, 2.5);
  units.attackStart(1, null);
  units.sync([{ e, x: 11.2, y: 10, dx: 0, dy: 0 }], -1, 1 / 60, 2.5);
  const hitRow = tpl.rows.attack.start + (tpl.entry.clips.attack.hit ?? 0) * BAKE_FPS;
  assert.ok(Math.abs(rowsOf() - hitRow) < 1e-4, `attack row ${rowsOf()} vs ${hitRow}`);
  // It dies in view: gone from the view, its corpse plays death where it fell.
  units.kill(1);
  units.sync([], -1, 1 / 60, 2.6);
  const after = layer.instances("drone_ranged");
  assert.equal(after.count, 1);
  assert.ok(inRange(after.anim[0], "death"));
  assert.ok(Math.abs(after.pose[0] - 11.2) < 1e-5 && Math.abs(after.pose[1] - 10) < 1e-5, "where it fell");
  // After the death clip and a moment more the corpse is gone.
  // (frame times as the game passes them: the time since the last frame)
  units.sync([], -1, tpl.entry.clips.death.duration + 0.5, 2.6 + (tpl.entry.clips.death.duration + 0.5));
  units.sync([], -1, 1 / 60, 2.7 + (tpl.entry.clips.death.duration + 0.5));
  assert.equal(layer.instances("drone_ranged").count, 0);
  units.dispose();
  layer.dispose();
});

test("a world file that is missing: one console line, no second fetch, placeholders stay; the kit takes a stand-in", async () => {
  const warnings: string[] = [];
  const fetched: string[] = [];
  const map = district as unknown as MapData;
  const need = neededFor(map);
  assert.ok(need.units.includes("drone_melee") && need.units.includes("scrap_hound") && need.structures.length === 3);
  const lib = new WorldLibrary({
    urls: { kit: Object.fromEntries(need.kit.map((k) => [k, `/assets/${k}.glb.gz`])), structures: { node: "/n", gate: "/g", core: "/c" }, units: {} },
    load: async (url, name) => {
      fetched.push(name);
      throw new Error(`404 for ${url}`);
    },
    warn: (l) => warnings.push(l),
  });
  await lib.request(map);
  await lib.request(map);
  assert.equal(new Set(fetched).size, fetched.length, "each file fetched once");
  // Units without a file in the build fail without a fetch; everything is said once.
  assert.equal(warnings.length, need.kit.length + need.structures.length + need.units.length);
  assert.ok(warnings.every((w) => /unavailable/.test(w)));
  assert.equal(lib.structure("gate"), null);
  assert.equal(lib.unit("drone_melee"), null);
  assert.ok(lib.kitSettled(map));
  const kit = lib.kit(map) as KitLibrary;
  assert.equal(kit.templates.size, 0);
  assert.equal(kit.missing.length, need.kit.length);
  // The unit layer keeps the placeholder when no model is there.
  const scene = new THREE.Scene();
  const layer = new UnitModelLayer(scene, false);
  const units = new UnitLayer(scene, balance as never, { layer, template: (n) => lib.unit(n), period: () => 1, muzzle: () => null });
  const e = unit(3, "drone", "melee", "B", 5, 5);
  units.sync([{ e, x: 5, y: 5, dx: 0, dy: 0 }], -1, 1 / 60, 1);
  assert.equal(units.visuals.get(3)?.um, null);
  assert.equal(units.visuals.get(3)?.body.visible, true);
  // Stand-ins of the kit: a missing 4 m edge is the 2 m edge, a missing floor the lane floor.
  const stub = (name: string): KitTemplate => ({ name, entry: {} as never, meshes: [], gltf: {} as never });
  const partial: KitLibrary = { templates: new Map([["wall_2m", stub("wall_2m")], ["ground_lane_4m", stub("ground_lane_4m")]]), missing: ["wall_4m", "ground_base_4m"], table: {} };
  assert.equal(kitPart(partial, "wall_4m")?.name, "wall_2m");
  assert.equal(kitPart(partial, "ground_base_4m")?.name, "ground_lane_4m");
  assert.equal(kitPart(partial, "facade_b"), null);
});
