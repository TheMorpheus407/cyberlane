// The rooms behind the ground-floor glazing of the lit fronts: two painted layers per shop, the lit rear wall and
// what stands near the glass (counter, people, hanging lamps), drawn at two depths behind the pane by the kit shader.
import * as THREE from "three";
import { streamTexture } from "./streamTexture.ts";

export interface ShopInterior {
  rear: THREE.Texture;
  near: THREE.Texture;
  /** The glazing in model metres: xMin, xMax, yMin, yMax. */
  box: THREE.Vector4;
  /** Depth of the room behind the pane in metres. */
  depth: number;
}

const kit = (name: string): string => new URL(`../../../../../art/world/gen/streetkit/${name}.webp`, import.meta.url).href;

const ROOMS: Record<string, { rear: string; near: string; coat: string; box: readonly [number, number, number, number]; depth: number }> = {
  hero_bao_front: { rear: kit("interior_bao_rear"), near: kit("interior_bao_near"), coat: "#3a2210", box: [-2.70, 2.70, 0.16, 2.04], depth: 2.5 },
  hero_sirene_front: { rear: kit("interior_sirene_rear"), near: kit("interior_sirene_near"), coat: "#3a2a14", box: [-2.58, 2.18, 0.12, 2.08], depth: 2.6 },
  hero_everrest_front: { rear: kit("interior_everrest_rear"), near: kit("interior_everrest_near"), coat: "#3a2210", box: [-2.56, 2.60, 0.14, 2.12], depth: 2.5 },
  hero_opaline_front: { rear: kit("interior_opaline_rear"), near: kit("interior_opaline_near"), coat: "#2c3238", box: [-2.44, 2.45, 0.14, 1.94], depth: 2.5 },
  hero_gloss_front: { rear: kit("interior_gloss_rear"), near: kit("interior_gloss_near"), coat: "#3a2410", box: [-2.33, 2.35, 0.27, 1.80], depth: 2.5 },
  hero_longwave_front: { rear: kit("interior_longwave_rear"), near: kit("interior_longwave_near"), coat: "#3a2410", box: [-2.46, 2.47, 0.20, 1.92], depth: 2.5 },
};

/** The interiors by kit part; their textures stream in after the match has started. */
export function shopInteriors(): { byPart: Map<string, ShopInterior>; textures: THREE.Texture[] } {
  const byPart = new Map<string, ShopInterior>();
  const textures: THREE.Texture[] = [];
  for (const [part, room] of Object.entries(ROOMS)) {
    const rear = streamTexture(room.rear, room.coat);
    const near = streamTexture(room.near, "rgba(0,0,0,0)");
    rear.anisotropy = 4;
    near.anisotropy = 4;
    textures.push(rear, near);
    byPart.set(part, { rear, near, box: new THREE.Vector4(...room.box), depth: room.depth });
  }
  return { byPart, textures };
}
