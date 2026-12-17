// HUSH's pooled shapes. All of them are rectangles: a box standing on its base, an upright quad, a quad hinged at
// one edge (a door leaf), a small tumbling quad (a chip of stone), a plate on the road and the quad a flame is
// drawn on. Sizes are given in metres through the mesh scale.
import * as THREE from "three";
import type { HeroPoolSpec } from "../heroFx/heroKit.ts";
import { FLAME_FRAG } from "./flameShader.ts";
import { GROUND_FRAG } from "./groundShader.ts";
import { HUSH_VERT } from "./shaderCommon.ts";
import { SLAB_FRAG } from "./slabShader.ts";

const box = (): THREE.BufferGeometry => new THREE.BoxGeometry(1, 1, 1).translate(0, 0.5, 0);
const upright = (): THREE.BufferGeometry => new THREE.PlaneGeometry(1, 1).translate(0, 0.5, 0);
const hinged = (): THREE.BufferGeometry => new THREE.PlaneGeometry(1, 1).translate(0.5, 0.5, 0);
const centred = (): THREE.BufferGeometry => new THREE.PlaneGeometry(1, 1);
const lying = (): THREE.BufferGeometry => new THREE.PlaneGeometry(1, 1).rotateX(-Math.PI / 2);

const shared = { vertex: HUSH_VERT, noise: false } as const;

export const HUSH_POOLS: Readonly<Record<string, HeroPoolSpec>> = {
  hushSlabs: { geometry: box, fragment: SLAB_FRAG, count: 44, renderOrder: 8.8, ...shared },
  hushPanels: { geometry: upright, fragment: SLAB_FRAG, count: 44, renderOrder: 8.9, ...shared },
  hushLeaves: { geometry: hinged, fragment: SLAB_FRAG, count: 8, renderOrder: 8.85, ...shared },
  hushChips: { geometry: centred, fragment: SLAB_FRAG, count: 140, renderOrder: 9.0, ...shared },
  hushPlates: { geometry: lying, fragment: GROUND_FRAG, count: 20, renderOrder: 6.45, groundFade: true, ...shared },
  hushFlames: { geometry: upright, fragment: FLAME_FRAG, count: 44, renderOrder: 9.02, ...shared },
};
