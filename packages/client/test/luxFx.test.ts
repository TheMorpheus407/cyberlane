import { describe, it } from "node:test";
import assert from "node:assert/strict";
import * as THREE from "three";
import { FigureFxPlanner } from "../src/game/figureFx/planner.ts";
import { heroFxKitOf } from "../src/game/heroFx/registry.ts";
import { isFinisher } from "../src/game/luxFx/basicAttackFx.ts";
import { makeBeamGeo, makeGroundQuadGeo, makeLightBladeGeo, makeLightConeGeo, makeSCurveGeo, makeUprightQuadGeo, sCurveOffset } from "../src/game/luxFx/geometries.ts";
import { aimOf } from "../src/game/luxFx/draw.ts";
import { isLuxSocket, LUX_SOCKET_HEIGHT, LUX_SOCKETS, resolveLuxSocket } from "../src/game/luxFx/sockets.ts";
import type { LuxSocket } from "../src/game/luxFx/sockets.ts";
import { TrailPath } from "../src/game/luxFx/trailPath.ts";
import { uplinkMoteInterval } from "../src/game/luxFx/uplinkFx.ts";
import { FxMeshEngine } from "../src/game/sudoFx/meshEngine.ts";
import { SudoFxManager } from "../src/game/sudoFx/sudoFxManager.ts";

describe("LUX sockets", () => {
  const skeleton = (names: string[]) => (_unit: number, bone: string, out: { name: string }) => {
    if (!names.includes(bone)) return false;
    out.name = bone;
    return true;
  };

  it("prefers the new figure's sockets and falls back to the build's names", () => {
    const out = { name: "" };
    assert.ok(resolveLuxSocket(skeleton(["socket_applicator_tip", "socket_hand_r"]), 1, "applicator", out));
    assert.equal(out.name, "socket_applicator_tip");
    assert.ok(resolveLuxSocket(skeleton(["socket_hand_r", "socket_shoulder_l", "spring_hair_end"]), 1, "applicator", out));
    assert.equal(out.name, "socket_hand_r");
    assert.ok(resolveLuxSocket(skeleton(["socket_hand_r", "socket_shoulder_l", "spring_hair_end"]), 1, "pip", out));
    assert.equal(out.name, "socket_shoulder_l");
    assert.ok(resolveLuxSocket(skeleton(["spring_hair_end"]), 1, "ponytail", out));
    assert.equal(out.name, "spring_hair_end");
  });

  it("reports a figure without any of the names, and has a height for every socket", () => {
    assert.equal(resolveLuxSocket(skeleton([]), 1, "pip", { name: "" }), false);
    for (const socket of Object.keys(LUX_SOCKETS) as LuxSocket[]) {
      assert.ok(isLuxSocket(socket));
      assert.ok(LUX_SOCKET_HEIGHT[socket] > 0.5 && LUX_SOCKET_HEIGHT[socket] < 2.2);
    }
    assert.equal(isLuxSocket("spring_tail_end"), false);
  });
});

describe("TrailPath (ribbon on a socket's path)", () => {
  it("keeps the newest samples, drops old ones and measures its length", () => {
    const path = new TrailPath(4, 0.01);
    for (let i = 0; i < 6; i++) path.push(i, 1, 0, i * 0.1);
    assert.equal(path.count, 4);
    assert.ok(Math.abs(path.travelled() - 3) < 1e-6);
    path.dropBefore(0.35);
    assert.equal(path.count, 2);
    path.clear();
    assert.equal(path.count, 0);
  });

  it("takes up the part of another path travelled since a given time", () => {
    const record = new TrailPath(8, 0.01);
    for (let i = 0; i < 6; i++) record.push(i, 1, 0, i * 0.1);
    const stroke = new TrailPath(8, 0.01);
    stroke.push(9, 9, 9, 0);
    stroke.copyFrom(record, 0.25);
    assert.equal(stroke.count, 3);
    assert.ok(Math.abs(stroke.travelled() - 2) < 1e-6);
    stroke.push(6, 1, 0, 0.6);
    assert.equal(stroke.count, 4);
    assert.equal(record.count, 6);
  });

  it("moves the newest sample instead of adding one when the point barely moved", () => {
    const path = new TrailPath(8, 0.05);
    path.push(0, 0, 0, 0);
    path.push(1, 0, 0, 0.1);
    path.push(1.01, 0, 0, 0.2);
    assert.equal(path.count, 2);
    assert.ok(Math.abs(path.travelled() - 1.01) < 1e-5);
  });

  it("writes a ribbon of constant width across the path as the viewer sees it", () => {
    const path = new TrailPath(8, 0.01);
    for (let i = 0; i < 5; i++) path.push(i * 0.5, 1 + Math.sin(i) * 0.2, 0, i);
    const positions = new Float32Array(8 * 6);
    const uvs = new Float32Array(8 * 4);
    const count = path.writeRibbon(positions, uvs, 0.1, 0, 0, -1);
    assert.equal(count, 10);
    for (let i = 0; i < 5; i++) {
      const o = i * 6;
      const width = Math.hypot(positions[o + 3] - positions[o], positions[o + 4] - positions[o + 1], positions[o + 5] - positions[o + 2]);
      assert.ok(Math.abs(width - 0.2) < 1e-5, `sample ${i} width ${width}`);
      // Viewed along -Z, the ribbon's width lies in the picture plane.
      assert.ok(Math.abs(positions[o + 5] - positions[o + 2]) < 1e-6);
    }
    assert.equal(uvs[0], 0);
    assert.equal(uvs[4 * 4], 1);
    assert.equal(new TrailPath(4).writeRibbon(positions, uvs, 0.1, 0, 0, -1), 0);
  });

  it("keeps its sides where the path doubles back", () => {
    const path = new TrailPath(8, 0.01);
    path.push(0, 0, 0, 0);
    path.push(1, 0, 0, 1);
    path.push(2, 0.1, 0, 2);
    path.push(1, 0.2, 0, 3);
    path.push(0, 0.3, 0, 4);
    const positions = new Float32Array(8 * 6);
    path.writeRibbon(positions, new Float32Array(8 * 4), 0.1, 0, 0, -1);
    for (let i = 1; i < 5; i++) {
      const a = (i - 1) * 6;
      const b = i * 6;
      const dot = (positions[a + 3] - positions[a]) * (positions[b + 3] - positions[b]) + (positions[a + 4] - positions[a + 1]) * (positions[b + 4] - positions[b + 1]);
      assert.ok(dot >= 0, `side flipped at sample ${i}`);
    }
  });
});

describe("LUX effect geometry", () => {
  it("builds finite meshes with UVs inside 0..1", () => {
    for (const geo of [makeGroundQuadGeo(), makeUprightQuadGeo(), makeSCurveGeo(), makeLightConeGeo(), makeLightBladeGeo(), makeBeamGeo()]) {
      const pos = geo.getAttribute("position");
      const uv = geo.getAttribute("uv");
      assert.ok(pos.count >= 4);
      assert.equal(uv.count, pos.count);
      for (let i = 0; i < pos.count; i++) {
        assert.ok(Number.isFinite(pos.getX(i)) && Number.isFinite(pos.getY(i)) && Number.isFinite(pos.getZ(i)));
        assert.ok(uv.getX(i) >= 0 && uv.getX(i) <= 1 && uv.getY(i) >= 0 && uv.getY(i) <= 1);
      }
      geo.dispose();
    }
  });

  it("the S-curve bends once to each side and ends on its axis", () => {
    assert.ok(Math.abs(sCurveOffset(0)) < 1e-9);
    assert.ok(Math.abs(sCurveOffset(1)) < 1e-9);
    assert.ok(sCurveOffset(0.25) > 0.08);
    assert.ok(sCurveOffset(0.75) < -0.08);
    assert.ok(Math.abs(sCurveOffset(0.25) + sCurveOffset(0.75)) < 1e-9);
    assert.ok(Number.isFinite(sCurveOffset(1.001)));
  });

  it("the spotlight cone stands on the road with its lamp at height 1", () => {
    const geo = makeLightConeGeo();
    geo.computeBoundingBox();
    const box = geo.boundingBox;
    assert.ok(box);
    assert.ok(Math.abs(box.min.y) < 1e-6 && Math.abs(box.max.y - 1) < 1e-6);
    assert.ok(Math.abs(box.max.x - 1) < 1e-3);
    geo.dispose();
  });
});

describe("LUX kit rules", () => {
  it("names the heavy steps of her combos", () => {
    assert.deepEqual([0, 1, 2, 3, 4, 5].map((s) => isFinisher(s, false)), [false, false, true, false, false, true]);
    assert.deepEqual([0, 1, 2, 3].map((s) => isFinisher(s, true)), [false, true, false, true]);
  });

  it("aims with a unit vector, its right-hand normal and the yaw of a +Z mesh", () => {
    const a = aimOf(0, 5);
    assert.deepEqual([a.ux, a.uy, a.nx, a.ny, a.yaw], [0, 1, 1, -0, 0]);
    const b = aimOf(3, 0);
    assert.ok(Math.abs(b.yaw - Math.PI / 2) < 1e-9);
    assert.ok(Math.abs(Math.hypot(aimOf(0, 0).ux, aimOf(0, 0).uy) - 0) < 1e-9);
  });

  it("raises the Uplink's motes toward the cut", () => {
    assert.ok(uplinkMoteInterval(0.2, 0) > uplinkMoteInterval(0.8, 0));
    assert.ok(uplinkMoteInterval(0.8, 0) > uplinkMoteInterval(1, 0.5));
  });

  it("keeps the generic Uplink and gesture trails away from her", () => {
    assert.ok(heroFxKitOf("lux") && heroFxKitOf("sudo"), "the generic Uplink renderer leaves figures with a kit out");
    const planner = new FigureFxPlanner();
    assert.equal(planner.startAttackTrail(1, 7, "lux", "melee", 0xff4f9a, 0, 0, 1, 0), null);
    assert.equal(planner.startCastTrail(1, 7, "lux", "line", 0xff4f9a, 0, 0, 1, 0), null);
    assert.ok(planner.startAttackTrail(1, 8, "sudo", "melee", 0xff4f9a, 0, 0, 1, 0));
    assert.ok(planner.startAttackTrail(1, 9, "hush", "melee", 0xff4f9a, 0, 0, 1, 0));
  });
});

describe("FxMeshEngine (pooled effect meshes)", () => {
  const camera = new THREE.PerspectiveCamera(40, 16 / 9, 0.1, 200);
  const frag = "void main() { gl_FragColor = vec4(1.0); }";
  const make = (anchor: ConstructorParameters<typeof FxMeshEngine>[3] = null) => {
    const scene = new THREE.Scene();
    const engine = new FxMeshEngine<"a">(scene, { a: { geometry: makeUprightQuadGeo(), fragmentShader: frag, count: 3, renderOrder: 9 } }, new THREE.Texture(), anchor);
    return { scene, engine, meshes: scene.children as THREE.InstancedMesh[] };
  };
  const poseAt = (m: THREE.InstancedMesh, index = 0) => {
    const mat = new THREE.Matrix4();
    const pos = new THREE.Vector3();
    const quat = new THREE.Quaternion();
    const scale = new THREE.Vector3();
    m.getMatrixAt(index, mat);
    mat.decompose(pos, quat, scale);
    return { pos, quat, scale };
  };

  it("animates a mesh over its life and frees it afterwards", () => {
    const { engine, meshes } = make();
    assert.equal(meshes.length, 1);
    engine.emit("a", 10, 1, 1, 2, 3, 0xffffff, 0xffffff, { vx: 2, sx0: 1, sx1: 3, easePower: 1 });
    assert.equal(engine.step(10.5, 1, camera), 1);
    const m = meshes.find((x) => x.visible);
    assert.ok(m);
    assert.equal(m.count, 1);
    const { pos, scale } = poseAt(m);
    assert.ok(Math.abs(pos.x - 2) < 1e-6);
    assert.ok(Math.abs(scale.x - 2) < 1e-6);
    assert.equal(engine.step(11.01, 1, camera), 0);
    assert.equal(meshes.filter((x) => x.visible).length, 0);
    engine.dispose();
  });

  it("finds a tagged mesh again instead of taking a second one", () => {
    const { engine, meshes } = make();
    for (let i = 0; i < 5; i++) engine.emit("a", 10 + i * 0.01, 0.1, i, 0, 0, 0xffffff, 0xffffff, { tag: 42 });
    assert.equal(engine.step(10.05, 1, camera), 1);
    const m = meshes.find((x) => x.visible);
    assert.ok(m);
    assert.equal(m.count, 1);
    engine.dispose();
  });

  it("rides an anchor and falls back to where it was last seen", () => {
    let there = true;
    const { engine, meshes } = make((unit, key, out) => {
      if (!there || unit !== 5 || key !== "pip") return false;
      out.set(4, 1.5, 6);
      return true;
    });
    engine.emit("a", 10, 1, 0, 0.2, 0, 0xffffff, 0xffffff, { anchorUnit: 5, anchorKey: "pip", anchorX: 1, anchorY: 1, anchorZ: 1 });
    engine.step(10.1, 1, camera);
    const m = meshes.find((x) => x.visible);
    assert.ok(m);
    assert.deepEqual(poseAt(m).pos.toArray().map((v) => Math.round(v * 100) / 100), [4, 1.7, 6]);
    there = false;
    engine.step(10.2, 1, camera);
    assert.deepEqual(poseAt(m).pos.toArray().map((v) => Math.round(v * 100) / 100), [4, 1.7, 6]);
    engine.dispose();
  });

  it("turns an aimed mesh toward its target and stretches it to the distance", () => {
    const { engine, meshes } = make();
    engine.emit("a", 10, 1, 0, 1, 0, 0xffffff, 0xffffff, { aimX: 3, aimY: 1, aimZ: 4, sx0: 0.1, sy0: 0.1, sz0: 1 });
    engine.step(10.1, 1, camera);
    const m = meshes.find((x) => x.visible);
    assert.ok(m);
    const { quat, scale } = poseAt(m);
    assert.ok(Math.abs(scale.z - 5) < 1e-6);
    const forward = new THREE.Vector3(0, 0, 1).applyQuaternion(quat);
    assert.ok(forward.distanceTo(new THREE.Vector3(0.6, 0, 0.8)) < 1e-6);
    engine.dispose();
  });
});


describe("LUX's kit in the effect manager (her stage)", () => {
  const team = 0xff4f9a;
  const cast = (castKind: "line" | "cone" | "circle" | "target" | "move" | "self", isUltimate: boolean) => ({
    unitId: 1, castKind, ox: 0, oy: 0, ax: isUltimate ? 0 : 4, ay: 0, mx: 0.4, mh: 1.3, my: 0, radius: isUltimate ? 4 : 3,
    angleDeg: isUltimate ? 0 : 70, length: isUltimate ? 0 : 6, width: isUltimate ? 0 : 0.6, windupSec: 0.1, teamHex: team,
    programId: isUltimate ? "pulse" : "p", isUltimate, targetId: isUltimate ? null : 2,
  });

  it("draws nothing for her in a match she does not play in", () => {
    const fx = new SudoFxManager(new THREE.Scene(), ["hush"], () => false);
    fx.onBasicHit("lux", 100, 2, 4, 1.15, 0, 1, 0, team, 2, false, 0, 0);
    fx.onCastStart("lux", 100, cast("line", false));
    assert.equal(fx.inHitStop(2, 100.01), false);
    fx.dispose();
  });

  it("builds her stage in her matches and drives her whole kit without a skeleton", () => {
    const scene = new THREE.Scene();
    const fx = new SudoFxManager(scene, ["lux", "lux", "hush"], () => false);
    assert.equal(heroFxKitOf("echo"), null);
    assert.equal(heroFxKitOf("lux")?.cutIn?.style?.className, "lux-look");

    const camera = new THREE.PerspectiveCamera(40, 16 / 9, 0.1, 200);
    camera.position.set(0, 20, 16);
    camera.lookAt(0, 0, 0);
    camera.updateMatrixWorld();
    const noBones = () => false;
    let now = 100;
    const frame = () => {
      now += 1 / 60;
      fx.update(now, 1 / 60, camera, [{ x: 0, z: 0, ring: 0.8 }]);
    };
    fx.onFigureFrame("lux", now, 1, 0, 0, team, noBones);
    fx.onBasicMeleeWindup("lux", now, 1, 1, 0, 0.2);
    fx.onBasicWindupFrame("lux", now, 1, true, 0.12);
    fx.onBasicWindupFrame("lux", now, 1, false, 0.2);
    fx.onBasicWindupFrame("lux", now, 1, false, 0.05);
    fx.onBasicMeleeRelease("lux", now, 1, 0, 0, 1, 0, team, 1);
    fx.onBasicRangedRelease("lux", now, 1, 0, 0, 0.4, 1.3, 0, 1, 0, team, 2);
    fx.onBasicHit("lux", now, 2, 4, 1.15, 0, 1, 0, team, 2, false, 0, 0);
    for (const castKind of ["line", "cone", "circle", "target", "move", "self"] as const) fx.onCastStart("lux", now, cast(castKind, false));
    fx.onCastStart("lux", now, cast("self", true));
    fx.onProgramProjectileFrame("lux", now, 77, 1, 1.1, 0, 1, 0, team);
    fx.onDashFrame("lux", now, 1, 1, 0, 1, 0, team);
    fx.onFigureFrame("lux", now, 1, 1, 0, team, noBones);
    fx.onProgramHit("lux", now, 2, 4, 1.15, 0, 1, 0, team, "target", true);
    fx.onTakeHit("lux", now, 1, 0, 1.1, 0, -1, 0, 0xd8f53a, true);
    fx.onKill("lux", now, 4, 0, team);
    assert.ok(fx.inHitStop(2, now + 0.01), "her hits hold their target for a moment");
    fx.onDeath("lux", now, 0, 0, team);
    fx.onRespawn("lux", now, 0, 0, team);
    const activeFx = (): number => scene.children.reduce((n, c) => {
      if (!c.visible) return n;
      if (c instanceof THREE.InstancedMesh) return n + ((c.material as THREE.Material).userData?.instancedFx ? c.count : 0);
      return c.type === "Mesh" ? n + 1 : n;
    }, 0);
    for (let i = 0; i < 40; i++) frame();
    assert.ok(activeFx() > 0, "effects are drawn");
    for (let i = 0; i < 240; i++) frame();
    assert.equal(activeFx(), 0, "every pooled mesh was returned");
    fx.dispose();
    assert.equal(scene.children.length, 0);
  });
});
