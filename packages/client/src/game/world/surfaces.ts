import { worldImage } from "./assetUrl.ts";
import * as THREE from "three";
import { streamTexture } from "./streamTexture.ts";
import type { FloorKind } from "../worldPlan.ts";

const road = worldImage("road");
const paving = worldImage("paving");
const metal = worldImage("roof");
const serviceConcrete = new URL("../../../../../art/world/gen/finishes/service-concrete.webp",import.meta.url).href;

export type Surface = FloorKind | "roof";

export function surfaceTexture(kind: Surface, low = false): THREE.Texture {
  const lane = low ? new URL("../../../../../art/world/gen/finishes/pavement-grain.webp",import.meta.url).href : road;
  const url = {lane,roof:metal,trench:serviceConcrete,base:paving,alley:paving}[kind];
  const texture = streamTexture(url, "#303d50");
  texture.wrapS = texture.wrapT = THREE.RepeatWrapping;
  texture.anisotropy = 4;
  texture.flipY = false;
  return texture;
}
