// Every figure with an effect kit of its own (`heroFx/registry.ts`) loads in a match: its model with a skeleton and
// every clip the clip director plays, the bone its kit charges on, its cut-in image, and its kit in an effect manager
// of a match it plays alone in: the pools build, the beats draw, all that was drawn is returned, nothing stays behind.
import assert from "node:assert/strict";
import fs from "node:fs";
import path from "node:path";
import { test } from "node:test";
import { fileURLToPath } from "node:url";
import * as THREE from "three";
import table from "../../../art/models/operatives/operatives_table.json" with { type: "json" };
import { CLIPS } from "../src/game/figureAnim.ts";
import type { CastKind } from "../src/game/figureFx/types.ts";
import { HERO_FX_KITS } from "../src/game/heroFx/registry.ts";
import { SudoFxManager } from "../src/game/sudoFx/sudoFxManager.ts";

interface GlbJson {
  nodes?: { name?: string }[];
  skins?: unknown[];
  animations?: { name?: string }[];
}

function glbJson(file: string): GlbJson {
  const buf = fs.readFileSync(file);
  return JSON.parse(buf.subarray(20, 20 + buf.readUInt32LE(12)).toString("utf8")) as GlbJson;
}

const TABLE: Readonly<Record<string, { glb: string } | undefined>> = table.figures;
const CAST_KINDS: readonly CastKind[] = ["line", "cone", "circle", "target", "move", "self"];
const TEAM = 0xff4f9a;

const drawnMeshes = (scene: THREE.Scene): number =>
  scene.children.reduce((n, c) => {
    if (!c.visible) return n;
    if (c instanceof THREE.InstancedMesh) return n + ((c.material as THREE.Material).userData?.instancedFx ? c.count : 0);
    return c.type === "Mesh" ? n + 1 : n;
  }, 0);

for (const [id, kit] of Object.entries(HERO_FX_KITS)) {
  test(`${id}: model, clips and cut-in image load, and its kit draws every beat in an effect manager`, () => {
    const entry = TABLE[id];
    assert.ok(entry, `${id} has an entry in operatives_table.json`);
    const glb = glbJson(path.resolve(import.meta.dirname, "../../../art/models", entry.glb));
    assert.ok((glb.skins ?? []).length > 0, `${id}.glb carries a skeleton`);
    const clips = new Set((glb.animations ?? []).map((a) => a.name));
    for (const clip of CLIPS) assert.ok(clips.has(clip), `${id}.glb has the clip ${clip}`);
    const nodes = new Set((glb.nodes ?? []).map((n) => n.name));
    if (kit.prepBone) assert.ok(nodes.has(kit.prepBone), `${id}.glb has the kit's charge bone ${kit.prepBone}`);
    if (kit.cutIn) assert.ok(fs.existsSync(fileURLToPath(kit.cutIn.artUrl())), `${id}'s cut-in image exists`);

    const scene = new THREE.Scene();
    const fx = new SudoFxManager(scene, [id], () => false);
    const camera = new THREE.PerspectiveCamera(40, 16 / 9, 0.1, 200);
    camera.position.set(0, 20, 16);
    camera.lookAt(0, 0, 0);
    camera.updateMatrixWorld();
    let now = 100;
    const frames = (n: number) => {
      for (let i = 0; i < n; i++) {
        now += 1 / 60;
        fx.update(now, 1 / 60, camera, [{ x: 0, z: 0, ring: 0.8 }]);
      }
    };
    // Past the shader warm-up, whose meshes are drawn in its first frames.
    frames(15);
    assert.equal(drawnMeshes(scene), 0);

    for (const pool of Object.keys(kit.pools)) fx.emit(pool, now, 0.5, 0, 1, 0, TEAM, TEAM, {});
    const noBones = () => false;
    fx.onFigureFrame(id, now, 1, 0, 0, TEAM, noBones);
    fx.onBasicPrep(id, now, 1, 0.4, 1.3, 0, TEAM, 0.5);
    fx.onBasicMeleeWindup(id, now, 1, 1, 0, 0.2);
    fx.onBasicWindupFrame(id, now, 1, false, 0.1);
    fx.onBasicMeleeRelease(id, now, 1, 0, 0, 1, 0, TEAM, 1);
    fx.onBasicRangedRelease(id, now, 1, 0, 0, 0.4, 1.3, 0, 1, 0, TEAM, 2);
    fx.onBasicShotFrame(id, now, 50, 1, 1.2, 0, 1, 0, TEAM, 2);
    fx.onBasicHit(id, now, 2, 4, 1.15, 0, 1, 0, TEAM, 2, false, 0, 0);
    for (const castKind of CAST_KINDS) {
      fx.onCastStart(id, now, { unitId: 1, castKind, ox: 0, oy: 0, ax: 4, ay: 0, mx: 0.4, mh: 1.3, my: 0, radius: 3, angleDeg: 70, length: 6, width: 0.6, windupSec: 0.1, teamHex: TEAM, programId: "p", isUltimate: false, targetId: 2 });
    }
    fx.onCastStart(id, now, { unitId: 1, castKind: "self", ox: 0, oy: 0, ax: 0, ay: 0, mx: 0.4, mh: 1.3, my: 0, radius: 4, angleDeg: 0, length: 0, width: 0, windupSec: 0.1, teamHex: TEAM, programId: "pulse", isUltimate: true, targetId: null });
    fx.onProgramProjectileFrame(id, now, 77, 1, 1.1, 0, 1, 0, TEAM);
    fx.onDashFrame(id, now, 1, 1, 0, 1, 0, TEAM);
    fx.onProgramHit(id, now, 2, 4, 1.15, 0, 1, 0, TEAM, "target", true);
    fx.onTakeHit(id, now, 1, 0, 1.1, 0, -1, 0, 0xd8f53a, true);
    fx.onKill(id, now, 4, 0, TEAM);
    fx.onDeath(id, now, 0, 0, TEAM);
    fx.onRespawn(id, now, 0, 0, TEAM);
    frames(20);
    assert.ok(drawnMeshes(scene) > 0, `${id}'s kit draws`);
    frames(300);
    assert.equal(drawnMeshes(scene), 0, `every mesh ${id}'s kit drew was returned`);
    fx.dispose();
    assert.equal(scene.children.length, 0, `nothing of ${id}'s kit stays in the scene`);
  });
}
