// The first pose travels with the client, so it can be drawn before the first GLB response.
import * as THREE from "three";
import { smoothedNormals } from "./toon.ts";
import type { KitMesh } from "./world/kit.ts";
import type { OpeningData } from "./vfxOpeningData.ts";
import { unpackMesh, unpackPalette } from "./vfxOpeningData.ts";

function geometryFor(part: ReturnType<typeof unpackMesh>, cornerUv: boolean): THREE.BufferGeometry {
  let geometry = new THREE.BufferGeometry();
  geometry.setAttribute("position", new THREE.BufferAttribute(part.position, 3));
  geometry.setAttribute("normal", new THREE.BufferAttribute(part.normal, 3));
  geometry.setIndex(new THREE.BufferAttribute(part.index, 1));
  // The projected paint has a separate atlas triangle per face. Keep the welded surface normals.
  if (cornerUv) geometry = geometry.toNonIndexed();
  geometry.setAttribute("uv", new THREE.BufferAttribute(part.uv, 2));
  geometry.setAttribute("toonNormal", geometry.getAttribute("normal"));
  geometry.setAttribute("outlineNormal", new THREE.BufferAttribute(smoothedNormals(geometry, 0), 3));
  return geometry;
}

/** Shared across matches like the GLB library. Only poses that appear need GPU resources. */
export class OpeningMeshLibrary {
  private readonly textures = new Map<string, THREE.DataTexture>();
  private readonly models = new Map<string, KitMesh[]>();
  private readonly data: OpeningData;

  constructor(data: OpeningData) {
    this.data = data;
  }

  texture(id: string, color: boolean): THREE.DataTexture {
    const key = color ? id + ":srgb" : id;
    const cached = this.textures.get(key);
    if (cached) return cached;
    const image = this.data.textures[id];
    const rgba = image ? unpackPalette(image) : new Uint8Array([0, 0, 0, 255]);
    const texture = new THREE.DataTexture(rgba, image?.width ?? 1, image?.height ?? 1);
    texture.colorSpace = color ? THREE.SRGBColorSpace : THREE.NoColorSpace;
    if (this.data.cornerUv) {
      texture.magFilter = THREE.LinearFilter;
      texture.minFilter = THREE.LinearFilter;
    }
    texture.needsUpdate = true;
    this.textures.set(key, texture);
    return texture;
  }

  get(name: string): KitMesh[] {
    const cached = this.models.get(name);
    if (cached) return cached;
    const meshes = (this.data.models[name] ?? []).map(part => ({
      geometry: geometryFor(unpackMesh(part, this.data.cornerUv ? this.data.textures[part.base] : undefined), this.data.cornerUv),
      base: this.texture(part.base, true),
      led: part.led ? this.texture(part.led, false) : null,
    }));
    this.models.set(name, meshes);
    return meshes;
  }
}
