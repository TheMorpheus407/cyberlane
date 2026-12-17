// The actors' rim width and what a light leaves in the wet air around it.
import assert from "node:assert/strict";
import { test } from "node:test";
import type * as THREE from "three";
import { RIM_WIDTH_PX, rimWidthPx } from "../src/game/render/actorRim.ts";
import { buildLampGlow, type LampGlowSpec } from "../src/game/world/atmosphere/lampGlow.ts";

const lamp: LampGlowSpec = { x: 10, y: 1.9, z: 20, r: 1, g: 0.6, b: 0.2, radius: 0.5 };

test("the rim keeps its width relative to the frame and never falls below a visible line", () => {
  assert.equal(rimWidthPx(900), RIM_WIDTH_PX);
  assert.equal(rimWidthPx(1800), RIM_WIDTH_PX * 2);
  assert.equal(rimWidthPx(300), 1.2);
});

test("every lantern and every lit window is one card of one draw; a window has no bright lens", () => {
  const glow = buildLampGlow([lamp, { ...lamp, radius: 4, haze: true }]);
  const geometry = (glow.mesh as THREE.Mesh).geometry as THREE.InstancedBufferGeometry;
  assert.equal(geometry.instanceCount, 2);
  const tint = geometry.getAttribute("iTint");
  assert.equal(tint.getW(0), 1);
  assert.equal(tint.getW(1), 0);
  glow.dispose();
});

test("no light, nothing drawn", () => {
  assert.equal(buildLampGlow([]).mesh, null);
});
