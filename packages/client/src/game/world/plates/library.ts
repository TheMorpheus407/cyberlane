/// <reference types="vite/client" />
import { cellKey, platesFor, type Plate } from "./layout.ts";
import type { MapData } from "@cyberlane/protocol";

export interface PaintedTile extends Plate { url: string }

export function paintedLibrary(map: MapData): { tiles: PaintedTile[]; covers(x: number, z: number): boolean } {
  const files = import.meta.glob<string>("../../../../../../art/world/gen/plates/*/*-low.webp",
    { eager: true, query: "?url", import: "default" });
  const tiles: PaintedTile[] = [];
  const keys = new Set<string>();
  for (const p of platesFor(map)) {
    const key = `${p.col}_${p.row}`;
    const prefix = `../../../../../../art/world/gen/plates/${map.id}/${key}`;
    const url = files[`${prefix}-low.webp`];
    if (url) {
      tiles.push({ ...p, url });
      keys.add(key);
    }
  }
  return { tiles, covers: (x, z) => keys.has(cellKey(x, z)) };
}
