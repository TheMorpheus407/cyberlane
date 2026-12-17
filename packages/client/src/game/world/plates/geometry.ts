import * as THREE from "three";
import type { MapData } from "@cyberlane/protocol";
import { cityLevels } from "../buildings/lowerCity.ts";
import { baseDropFloor, OVERLOOK_UNDERCUT, overlookNorth, southOverlook } from "../overlook.ts";
import { FaceSource } from "./faceSource.ts";
import { CELL_DEPTH, CELL_WIDTH, projectedZ, type Plate } from "./layout.ts";

export function receiverGeometry(map: MapData, tile: Plate): THREE.BufferGeometry {
  const vertices: number[] = [], indices: number[] = [];
  const frames: number[] = [];
  function quad(points: number[][], source: number): void {
    const start = vertices.length / 3;
    for (const point of points) {
      vertices.push(...point);
      frames.push(1,0,1,source);
    }
    indices.push(start, start + 1, start + 2, start, start + 2, start + 3);
  }
  const l = tile.x - CELL_WIDTH / 2, r = l + CELL_WIDTH;
  const t = tile.z - CELL_DEPTH / 2, b = t + CELL_DEPTH;
  function platform(x0: number, z0: number, x1: number, z1: number, height: number, source: number): void {
    const offset = -projectedZ(0,height);
    const xMin = Math.max(l,x0), xMax = Math.min(r,x1);
    const zMin = Math.max(t+offset,z0), zMax = Math.min(b+offset,z1);
    if (xMin < xMax && zMin < zMax) {
      quad([[xMin,height,zMin],[xMax,height,zMin],[xMax,height,zMax],[xMin,height,zMax]],source);
    }
  }
  function ring(inner: number, outer: number, height: number): void {
    const {width,height: depth} = map;
    platform(-outer,-outer,-inner,depth+outer,height,FaceSource.plate);
    platform(width+inner,-outer,width+outer,depth+outer,height,FaceSource.plate);
    platform(-inner,-outer,width+inner,-inner,height,FaceSource.plate);
    platform(-inner,depth+inner,width+inner,depth+outer,height,FaceSource.plate);
  }
  const {deck,gallery,galleryDepth,street} = cityLevels;
  platform(0,0,map.width,map.height,deck,FaceSource.deck);
  ring(0,galleryDepth,gallery);
  ring(galleryDepth,Infinity,street);
  // The promenade under the opening south of the bottom lane, at the gallery's level and joined to it.
  const overlook = southOverlook(map);
  if (overlook) platform(overlook.west,overlookNorth(overlook,overlook.west)-OVERLOOK_UNDERCUT,overlook.east,map.height,overlook.floor,FaceSource.plate);
  // The lower street under the two openings of the deck beside each base (the material cuts them out of the deck),
  // at the gallery's level and joined to the gallery beyond the map's edge: the eye meets wet paving, not nothing.
  for (const base of map.bases) {
    const floor = baseDropFloor(map, base);
    platform(floor.west, floor.north, floor.east, floor.south, gallery, FaceSource.plate);
  }
  const geometry = new THREE.BufferGeometry();
  geometry.setAttribute("position", new THREE.Float32BufferAttribute(vertices, 3));
  geometry.setAttribute("faceFrame", new THREE.Float32BufferAttribute(frames, 4));
  geometry.setIndex(indices);
  geometry.computeBoundingSphere();
  return geometry;
}
