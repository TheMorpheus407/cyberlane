import * as THREE from "three";
import type { StructureView } from "@cyberlane/sim";
import { TEAM_COLOR } from "../colors.ts";
import { structureLightsNear } from "./structureLightPlan.ts";

/** The nearest structure's light and the second nearest's: two Nodes can stand in one frame. */
export const structureLight = {
  emitter: { value: new THREE.Vector4() },
  signal: { value: new THREE.Color() },
  emitterFar: { value: new THREE.Vector4() },
  signalFar: { value: new THREE.Color() },
};

export function reflectStructure(sources: StructureView[], x: number, y: number): void {
  const lamps = structureLightsNear(sources, x, y);
  for (const [i, emitter, signal] of [
    [0, structureLight.emitter.value, structureLight.signal.value],
    [1, structureLight.emitterFar.value, structureLight.signalFar.value],
  ] as const) {
    const lamp = lamps[i];
    if (!lamp) { emitter.w = 0; continue; }
    const core = lamp.kind === "core";
    emitter.set(lamp.x, lamp.y, core ? 1.80 : 0.95, core && !lamp.vulnerable ? 0.36 : 0.88);
    signal.setHex(TEAM_COLOR[lamp.team]);
  }
}

// Subtle grounded wet-asphalt contact gleam below the nearest Nodes/Core, broken by puddles and roughness.
// Keeps High/Medium anchored to the real 3D planar mirror while giving Low tier a clean, smudge-free glow.
export const STRUCTURE_SPILL = /* glsl */ `
  uniform vec4 emitter;
  uniform vec3 signal;
  uniform vec4 emitterFar;
  uniform vec3 signalFar;
  vec3 signalPool(vec4 from, vec3 colour, vec2 xz, vec2 bend, float puddle, float facet) {
    if (from.w < 0.01) return vec3(0.0);
    vec2 p = (xz - from.xy + bend * vec2(0.35, 0.65)) / max(0.5, from.z);
    float south = max(0.0, p.y - 0.15);
    float tight = exp(-p.x * p.x * 6.0 - (p.y - 1.25) * (p.y - 1.25) * 0.58);
    float tail = exp(-p.x * p.x * 9.5 - south * 0.72) * smoothstep(0.0, 0.45, p.y);
    // Its signal colour also lies around its foot as a soft pool, so the structure stands in its own light.
    float foot = exp(-dot(p, p) * 0.26);
    float lobe = tight * 0.62 + tail * 0.34 + foot * 0.5;
    return colour * from.w * lobe * mix(0.5, 1.08, puddle) * (0.38 + 0.78 * facet);
  }
  vec3 signalSpill(vec2 xz, vec2 bend, float puddle, float facet) {
    return signalPool(emitter, signal, xz, bend, puddle, facet) + signalPool(emitterFar, signalFar, xz, bend, puddle, facet);
  }
  // Playable-build soft vertical turret reflection lobe for Backstreet's wide wet lane.
  vec3 signalSpillBuild(vec2 xz, vec2 bend, float film, float facet) {
    if (emitter.w < 0.01) return vec3(0.0);
    float rad = max(0.5, emitter.z * 0.874);
    float power = emitter.w * 0.773;
    vec2 p = (xz - emitter.xy + 0.32 * bend) / rad;
    p.y -= 2.85;
    float lobe = exp(-dot(p * p, vec2(1.34, 0.079)));
    return signal * power * lobe * (0.12 + film * 0.86) * (0.48 + 0.45 * facet);
  }
`;
