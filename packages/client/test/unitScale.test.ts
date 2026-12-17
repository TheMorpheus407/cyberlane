// Client visual scaling test for buyable Operative chassis size (body, ground ring, and health bar anchor).
import assert from "node:assert/strict";
import { readFileSync } from "node:fs";
import { dirname, join } from "node:path";
import { test } from "node:test";
import { fileURLToPath } from "node:url";
import * as THREE from "three";
import type { BalanceData, EntityView } from "@cyberlane/protocol";
import { UnitLayer } from "../src/game/units.ts";
import type { BarLayer } from "../src/game/bars.ts";
import { BodyContact } from "../src/game/bodyContact.ts";
import { fieldMaterial } from "../src/game/field/material.ts";
import { createUnitMaterial } from "../src/game/world/unitShader.ts";
import { objectiveBurst, type Emission } from "../src/game/objectiveBurst.ts";
import { Shape } from "../src/game/vfxParticle.ts";

const CONTENT = join(dirname(fileURLToPath(import.meta.url)), "..", "..", "..", "content");
const balance = JSON.parse(readFileSync(join(CONTENT, "balance.json"), "utf8")) as BalanceData;

function makeOp(id: number, radius: number): EntityView {
  return {
    id,
    kind: "operative",
    subtype: "",
    team: "A",
    x: 10,
    y: 10,
    radius,
    integrity: 600,
    maxIntegrity: 600,
    seat: 0,
    lane: null,
    targetId: null,
    sourceId: null,
    inert: false,
    shield: 0,
    moveSpeed: 5,
    effects: [],
    disabled: false,
    rooted: false,
    casting: null,
    vx: 0,
    vy: 0,
    rangeLeft: 0,
    program: null,
    vision: 14,
    hidden: false,
    detects: false,
    attackCharge: 0,
    buffs: [],
    expiresIn: 0,
  };
}

test("UnitLayer scales Operative body, ground ring and health bar anchor with entity radius", () => {
  const scene = new THREE.Scene();
  const units = new UnitLayer(scene, balance);
  const small = makeOp(1, 0.5);
  const big = makeOp(2, 1.25);

  units.sync(
    [
      { e: small, x: 10, y: 10, dx: 1, dy: 0 },
      { e: big, x: 15, y: 10, dx: 1, dy: 0 },
    ],
    1,
    1 / 60,
    1,
  );

  const vSmall = units.visuals.get(1);
  const vBig = units.visuals.get(2);
  assert.ok(vSmall && vBig);
  assert.ok(Math.abs(vSmall.body.scale.x - 1) < 1e-6);
  assert.ok(Math.abs(vBig.body.scale.x - 2.5) < 1e-6, `big body scales 2.5x: ${vBig.body.scale.x}`);
  assert.ok(vBig.ring && Math.abs(vBig.ring.scale.x - 2.5) < 1e-6, `big ring scales 2.5x: ${vBig.ring?.scale.x}`);

  const barHeights = new Map<number, number>();
  const mockBars = {
    add(_x: number, y: number, _z: number, _w: number, _h: number, _f: number, _c: number, _m: number, _a: number, opt?: { key?: number }) {
      if (opt?.key !== undefined) barHeights.set(opt.key, y);
    },
  } as unknown as BarLayer;
  units.bars(mockBars, "A", 1, null);
  assert.ok((barHeights.get(2) ?? 0) > (barHeights.get(1) ?? 0) * 2.4, "health bar anchor rises proportionally");
  units.dispose();
});

test("a kiting release turns the socket parent before the next movement sample", () => {
  const units = new UnitLayer(new THREE.Scene(),balance);
  const e = makeOp(1,0.5), t = performance.now()/1000;
  const draw = [{e,x:10,y:10,dx:1,dy:0}];
  units.sync(draw,1,1/60,t);
  units.face(1,5,10,true);
  const v = units.visuals.get(1)!;
  assert.equal(v.group.rotation.y,-Math.PI/2);
  units.sync(draw,1,1/60,t+.05);
  assert.equal(v.group.rotation.y,-Math.PI/2);
  units.sync(draw,1,1/60,t+.3);
  assert.notEqual(v.group.rotation.y,-Math.PI/2);
  units.dispose();
});

test("merged field shaders keep rim-only hit flashes, Marching Wrecker team cowl tinting, and Relay/Wrecker bursts", () => {
  const tex = new THREE.DataTexture(new Uint8Array([255, 255, 255, 255]), 1, 1);
  const fMat = fieldMaterial("turret", "A", tex, tex, { value: 0 });
  const mesh = new THREE.Mesh(new THREE.BufferGeometry(), fMat);
  new BodyContact().attach(mesh, true);
  assert.ok(fMat.uniforms.contactLight && fMat.uniforms.contactColor);
  assert.ok(fMat.fragmentShader.includes("normalize(n)"), "fieldMaterial patches rim flash using its declared 'n' normal varying");
  assert.ok(!fMat.fragmentShader.includes("vNormalW"), "fieldMaterial must not reference undeclared vNormalW");
  fMat.dispose();

  const uMat = createUnitMaterial(tex, tex, tex);
  assert.ok(uMat.fragmentShader.includes("ledTex.g - ledTex.r"), "unitShader preserves Marching Wrecker top cowl armorMask");
  assert.ok(uMat.fragmentShader.includes("varying vec4 vFlash;") && uMat.fragmentShader.includes("vFlash.a * rim"), "unitShader preserves rim-only vec4 hit flash");
  uMat.dispose();
  tex.dispose();

  const relayFx: Emission[] = [];
  objectiveBurst("relay", 0, 0, 0xff4f9a, 1.8, false, p => relayFx.push(p));
  assert.ok(relayFx.some(p => p.shape === Shape.Ring) && relayFx.some(p => p.shape === Shape.Column));

  const wreckerFx: Emission[] = [];
  objectiveBurst("wrecker", 0, 0, 0xffa812, 2.0, false, p => wreckerFx.push(p));
  assert.ok(wreckerFx.some(p => p.shape === Shape.Pressure) && wreckerFx.some(p => p.shape === Shape.Glow) && wreckerFx.some(p => p.shape === Shape.Smoke));
});
