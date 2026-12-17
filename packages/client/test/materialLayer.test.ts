import assert from "node:assert/strict";
import { test } from "node:test";
import { EMISSIVE_GAIN, factorOrmTexture, materialUniforms, setMaterialLayer } from "../src/game/world/materialLayer.ts";

const texel = (rough: number, metal: number): number[] => Array.from(factorOrmTexture(rough, metal).image.data as Uint8Array);

test("a part's glTF factors become its roughness and metal texel, shared per pair", () => {
  setMaterialLayer(true);
  assert.deepEqual(texel(0.34, 0.58), [255, 87, 148, 255]);
  assert.equal(factorOrmTexture(0.34, 0.58), factorOrmTexture(0.34, 0.58));
  assert.notEqual(factorOrmTexture(0.34, 0.58), factorOrmTexture(0.36, 0.22));
});

test("switching the layer off restores the build's matte texel and the uniform, and on brings both back", () => {
  setMaterialLayer(false);
  assert.equal(materialUniforms.materialLayer.value, 0);
  assert.deepEqual(texel(0.34, 0.58), [255, 214, 0, 255]);
  assert.deepEqual(texel(0.2, 0.9), [255, 214, 0, 255]);
  setMaterialLayer(true);
  assert.equal(materialUniforms.materialLayer.value, 1);
  assert.deepEqual(texel(0.2, 0.9), [255, 51, 230, 255]);
});

test("lights clear the bloom threshold of the HDR frame", () => {
  assert.ok(EMISSIVE_GAIN * 0.74 > 1.14);
});
