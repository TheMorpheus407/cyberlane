import * as THREE from "three";
import data from "../../../../art/vfx/gen/opening/actor.json" with { type: "json" };
import { OpeningMeshLibrary } from "./vfxOpeningMesh.ts";
import { createOutlineMaterial, createToonMaterial } from "./toon.ts";
import { createStructMaterial, createStructOutlineMaterial } from "./worldShaders.ts";
import { CORE_DIM } from "./structureDirector.ts";
import { STRUCTURE_TABLE } from "./worldLibrary.ts";

const library = new OpeningMeshLibrary(data);
const poses = new Map<string, THREE.Mesh>();

/** A compact bake of the selected model in its own idle pose, at its authored scale and facing. */
export function openingActor(id: string, color: number, outlines: boolean): THREE.Mesh | null {
  const key = `${id}:${color}:${outlines}`;
  const cached = poses.get(key);
  if (cached) return cached.clone();
  const parts = library.get(id);
  if (!parts.length) return null;
  const core = id === "core";
  const team = new THREE.Color(color);
  const [body, ...attachments] = parts.map(part => {
    const mask = part.led ?? library.texture("", false);
    const material = core ? createStructMaterial(part.base, mask, team, true) : createToonMaterial(part.base, mask, team, 0.4);
    if (core) material.uniforms.corePower.value = CORE_DIM;
    const mesh = new THREE.Mesh(part.geometry, material);
    if (outlines) mesh.add(new THREE.Mesh(part.geometry, core ? createStructOutlineMaterial(true) : createOutlineMaterial()));
    return mesh;
  });
  for (const attachment of attachments) body.add(attachment);
  const radius = core ? STRUCTURE_TABLE.core.radius * 0.96 : 0.46;
  const shadow = new THREE.Mesh(
    new THREE.CircleGeometry(radius, 32).rotateX(-Math.PI / 2),
    new THREE.MeshBasicMaterial({ color: 0, transparent: true, depthWrite: false, opacity: 0.32 }),
  );
  shadow.position.y = core ? 0.012 : 0.015;
  shadow.renderOrder = 1;
  body.add(shadow);
  poses.set(key, body);
  return body.clone();
}
