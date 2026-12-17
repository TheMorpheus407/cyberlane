import assert from "node:assert/strict";
import { test } from "node:test";
import * as THREE from "three";
import { CEL_CONTACT_GLSL, CEL_SHADOW_GLSL, celShadowUniforms, setCelShadows } from "../src/game/render/celShadow.ts";

test("without a drawn map the shadow sampler still holds a compared depth texture", () => {
  const map = celShadowUniforms.celShadowMap.value;
  assert.ok(map instanceof THREE.DepthTexture);
  assert.equal(map.compareFunction, THREE.LessEqualCompare);
  assert.ok(map.version > 0, "the placeholder is uploaded, or the browser refuses draws that declare the sampler");
  assert.equal(celShadowUniforms.celShadowFit.value.x, 0);
});

test("the switch turns cast and contact shadows off and on without touching the map", () => {
  const map = celShadowUniforms.celShadowMap.value;
  setCelShadows(false);
  assert.equal(celShadowUniforms.celShadowFit.value.w, 0);
  setCelShadows(true);
  assert.equal(celShadowUniforms.celShadowFit.value.w, 1);
  assert.equal(celShadowUniforms.celShadowMap.value, map);
});

test("no GLSL reserved word is used as a name in the shadow chunks", () => {
  for (const chunk of [CEL_SHADOW_GLSL, CEL_CONTACT_GLSL]) assert.doesNotMatch(chunk, /\b(float|vec3|vec2)\s+(cast|input|output|sample|filter)\b/);
});
