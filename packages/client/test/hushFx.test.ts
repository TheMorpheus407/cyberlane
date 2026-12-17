import { describe, it } from "node:test";
import assert from "node:assert/strict";
import * as THREE from "three";
import { HERO_FX_KITS, heroFxKitOf, heroKitReplaces } from "../src/game/heroFx/registry.ts";
import { HUSH_KIT } from "../src/game/hushFx/hushKit.ts";
import { FLAME_COUNT, aimOf, flameRow, flameTurn, leafSwing, litCount, procession, rimPoints, strikeWeight, wakeSlabHeight, yawAlong } from "../src/game/hushFx/layout.ts";
import { HUSH_POOLS } from "../src/game/hushFx/pools.ts";
import { FxMeshEngine } from "../src/game/sudoFx/meshEngine.ts";

const near = (a: number, b: number, eps = 1e-9): boolean => Math.abs(a - b) < eps;

describe("HUSH's kit in the registry", () => {
  it("is the kit of HUSH, and no kit is handed out for an id without one", () => {
    assert.equal(heroFxKitOf("hush"), HUSH_KIT);
    assert.equal(heroFxKitOf("echo"), null);
    assert.equal(heroFxKitOf(null), null);
  });

  it("keeps every kit's pool names apart, so all kits can be built in one match", () => {
    const names = Object.values(HERO_FX_KITS).flatMap((kit) => Object.keys(kit.pools));
    assert.equal(new Set(names).size, names.length);
    for (const name of Object.keys(HUSH_POOLS)) assert.ok(name.startsWith("hush"));
  });

  it("resolves HUSH's emitter socket, which an older figure answers with its right hand", () => {
    assert.equal(HUSH_KIT.prepBone, "socket_emitter");
  });

  it("leaves out the build's shot, strokes, re-entry column, impact and telegraph fill for him", () => {
    for (const effect of ["shotBolt", "handTrails", "respawnColumn", "basicImpact", "telegraphFill"] as const) assert.ok(heroKitReplaces("hush", effect));
  });
});

/** One of his pools as the effect manager builds it, on its own engine. */
function engineOf(name: string): { scene: THREE.Scene; engine: FxMeshEngine<string> } {
  const scene = new THREE.Scene();
  const spec = HUSH_POOLS[name];
  const engine = new FxMeshEngine<string>(scene, { [name]: { geometry: spec.geometry(), fragmentShader: spec.fragment, vertexShader: spec.vertex, count: spec.count, renderOrder: spec.renderOrder, noise: spec.noise, groundFade: spec.groundFade } }, new THREE.Texture());
  return { scene, engine };
}

describe("pooled effect meshes", () => {
  const camera = new THREE.PerspectiveCamera(40, 16 / 9, 0.1, 200);

  it("draws by name and retires a mesh at the end of its life", () => {
    const { scene, engine } = engineOf("hushSlabs");
    engine.emit("hushSlabs", 10, 0.5, 1, 0, 2, 0xff4f9a, 0xede6d8, { sx0: 1, sy0: 0.1, sy1: 2, easePower: 1 });
    assert.equal(engine.step(10.25, 1, camera), 1);
    const mesh = scene.children.find((c) => c.visible) as THREE.InstancedMesh;
    assert.equal(mesh.count, 1);
    const mat = new THREE.Matrix4();
    const pos = new THREE.Vector3();
    const quat = new THREE.Quaternion();
    const scale = new THREE.Vector3();
    mesh.getMatrixAt(0, mat);
    mat.decompose(pos, quat, scale);
    assert.ok(near(scale.y, 1.05, 1e-6));
    assert.equal(engine.step(10.6, 1, camera), 0);
    assert.equal(scene.children.some((c) => c.visible), false);
    engine.dispose();
    assert.equal(scene.children.length, 0);
  });

  it("keeps a tagged mesh in its slot while it is refreshed", () => {
    const { scene, engine } = engineOf("hushFlames");
    for (let frame = 0; frame < 5; frame++) engine.emit("hushFlames", frame * 0.016, 0.09, 0, 0, 0, 0, 0, { tag: 77 });
    engine.step(0.07, 1, camera);
    const mesh = scene.children.find((c) => c.visible) as THREE.InstancedMesh;
    assert.equal(mesh.count, 1);
    engine.dispose();
  });
});

describe("HUSH's row of five flames", () => {
  it("has five flames, evenly spaced, with the middle one on the centre", () => {
    const row = flameRow(10, 4, 1, 0, 0.5);
    assert.equal(row.length, FLAME_COUNT);
    assert.equal(FLAME_COUNT, 5);
    assert.ok(near(row[2].x, 10) && near(row[2].z, 4));
    assert.ok(near(row[4].x - row[0].x, 2.0));
    // The axis need not be normalised.
    assert.ok(near(flameRow(0, 0, 0, 7, 1)[4].z, 2));
  });

  it("lights in order from the first to the last, and goes out from the outside in", () => {
    assert.deepEqual([0, 1, 2, 3, 4].map((i) => flameTurn(i, "inOrder")), [0, 0.25, 0.5, 0.75, 1]);
    assert.deepEqual([0, 1, 2, 3, 4].map((i) => flameTurn(i, "outsideIn")), [0, 0.5, 1, 0.5, 0]);
    assert.deepEqual([0, 1, 2, 3, 4].map((i) => flameTurn(i, "together")), [0, 0, 0, 0, 0]);
  });

  it("counts the lights of a channel in: one at the start, all five at the end, never more", () => {
    assert.equal(litCount(0), 1);
    assert.equal(litCount(0.5), 3);
    assert.equal(litCount(0.99), 5);
    assert.equal(litCount(1), 5);
    assert.equal(litCount(7), 5);
    assert.equal(litCount(-1), 1);
  });
});

describe("HUSH's combos", () => {
  it("makes the third shot and the second blow the heavy ones", () => {
    assert.deepEqual([0, 1, 2, 3].map((s) => strikeWeight(s, false).heavy), [false, false, true, false]);
    assert.deepEqual([0, 1, 2].map((s) => strikeWeight(s, true).heavy), [false, true, false]);
    assert.ok(strikeWeight(2, false).scale > strikeWeight(1, false).scale);
    assert.ok(strikeWeight(1, false).scale > strikeWeight(0, false).scale);
    assert.ok(strikeWeight(2, false).steps > strikeWeight(0, false).steps);
  });

  it("moves a heavy man by a hand's width at most", () => {
    for (const step of [0, 1, 2]) assert.ok(strikeWeight(step, false).recoil <= 0.08);
    for (const step of [0, 1, 2]) assert.ok(strikeWeight(step, false).hitStop <= 0.06 && strikeWeight(step, true).hitStop <= 0.06);
  });
});

describe("HUSH's cast shapes on the ground", () => {
  it("stands the procession inside the line, a pace apart, starting in front of him", () => {
    const slabs = procession(8);
    assert.ok(slabs[0] >= 1);
    assert.ok(slabs[slabs.length - 1] <= 8);
    for (let i = 1; i < slabs.length; i++) assert.ok(near(slabs[i] - slabs[i - 1], 0.95));
    assert.equal(procession(0.3).length, 1);
  });

  it("opens the door leaves from crossed in front of him to the two edges of the cone", () => {
    const aim = aimOf(1, 0);
    const half = Math.PI / 6;
    const right = leafSwing(aim.yaw, half, 1);
    const left = leafSwing(aim.yaw, half, -1);
    // A leaf at yaw y points along (cos y, -sin y) on the ground.
    const dir = (yaw: number): [number, number] => [Math.cos(yaw), -Math.sin(yaw)];
    const [rx, rz] = dir(right.to);
    const [lx, lz] = dir(left.to);
    assert.ok(near(rx, Math.cos(half), 1e-6) && near(lx, Math.cos(half), 1e-6));
    // His right is (uy, -ux) = (0, -1) when he aims along +x.
    assert.ok(rz < 0 && lz > 0);
    // Crossed at the start: each leaf begins on the other one's side of the aim.
    assert.ok(dir(right.from)[1] > 0 && dir(left.from)[1] < 0);
  });

  it("turns an upright quad's long side along a ground direction", () => {
    const yaw = yawAlong(0, 1);
    assert.ok(near(Math.cos(yaw), 0, 1e-9) && near(-Math.sin(yaw), 1, 1e-9));
  });

  it("sets the candles of an area evenly on its rim", () => {
    const pts = rimPoints(3, -2, 2.5, 5);
    assert.equal(pts.length, 5);
    for (const p of pts) assert.ok(near(Math.hypot(p.x - 3, p.z + 2), 2.5, 1e-9));
    // The first stands straight behind the centre (smaller z is further from the camera).
    assert.ok(near(pts[0].x, 3, 1e-9) && pts[0].z < -2);
  });

  it("steps the wall of his wake down behind him without ever dropping below a man's hip", () => {
    assert.ok(wakeSlabHeight(0) > wakeSlabHeight(1));
    for (let i = 0; i < 12; i++) assert.ok(wakeSlabHeight(i) >= 0.9 && wakeSlabHeight(i) <= 2.3);
  });
});
