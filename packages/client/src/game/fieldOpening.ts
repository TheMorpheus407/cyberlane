import * as THREE from "three";
import opening from "../../../../art/models/field/opening.json" with { type: "json" };
import { OpeningMeshLibrary } from "./vfxOpeningMesh.ts";
import { structureEnamel } from "./field/enamel.ts";

const geometry = new OpeningMeshLibrary(opening);
const cache = new Map<string, THREE.Mesh>();
const sources = new Map<string, ReturnType<typeof sourceParts>>();

function sourceParts(name: string) {
  return geometry.get(name).map(part => ({ ...part, name, led: part.led ?? geometry.texture("", false) }));
}

export function openingParts(name: string) {
  let parts = sources.get(name);
  if (!parts) { parts = sourceParts(name); sources.set(name, parts); }
  return parts;
}

/** A decimated, textured pose available before the match's first asset response. */
export function fieldOpening(name: string, team: number): THREE.Mesh {
  const key = name + "/" + team;
  const cached = cache.get(key);
  if (cached) return cached.clone();
  const parts = geometry.get(name);
  if (!parts.length) throw new Error("Missing field opening pose " + name);
  const tint = new THREE.Color(team);
  const meshes = parts.map(part => {
    const mat = structureEnamel(part.base, part.led ?? geometry.texture("", false), tint, false);
    return new THREE.Mesh(part.geometry, mat);
  });
  const [body, ...children] = meshes;
  if (children.length) body.add(...children);
  cache.set(key, body);
  return body.clone();
}
