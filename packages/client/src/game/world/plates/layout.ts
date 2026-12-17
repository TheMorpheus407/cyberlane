import type { MapData } from "@cyberlane/protocol";

export const PLATE_WIDTH = 43.2;
export const PITCH = 52 * Math.PI / 180;
export const PLATE_DEPTH = PLATE_WIDTH * 2 / (3 * Math.sin(PITCH));
const STRIDE = 0.75;

export interface Plate {
  col: number;
  row: number;
  x: number;
  z: number;
}

export function plateAt(col: number, row: number): Plate {
  return { col, row, x: 92 + col * PLATE_WIDTH * STRIDE, z: 27.7 + row * PLATE_DEPTH * STRIDE };
}

export function projectedZ(z: number, height: number): number {
  return z - height / Math.tan(PITCH);
}

export function platesFor(map: Pick<MapData, "width" | "height">): Plate[] {
  const result: Plate[] = [];
  // At maximum zoom the far corners of an ultrawide viewport extend beyond the playable deck.
  const stepX = PLATE_WIDTH * STRIDE, stepZ = PLATE_DEPTH * STRIDE;
  for (let row = Math.round((-28 - 27.7) / stepZ); row <= Math.round((map.height + 24 - 27.7) / stepZ); row++) {
    for (let col = Math.round((-44 - 92) / stepX); col <= Math.round((map.width + 44 - 92) / stepX); col++) {
      result.push(plateAt(col, row));
    }
  }
  return result;
}

export const CELL_WIDTH = PLATE_WIDTH * STRIDE;
export const CELL_DEPTH = PLATE_DEPTH * STRIDE;

/** Streets beyond the native lower-city models still receive a painting. */
export function horizonTile(map: Pick<MapData, "width" | "height">, tile: Plate): boolean {
  return tile.x - CELL_WIDTH / 2 < -14 || tile.x + CELL_WIDTH / 2 > map.width + 14 ||
    tile.z - CELL_DEPTH / 2 < projectedZ(-14,-12) || tile.z + CELL_DEPTH / 2 > projectedZ(map.height+14,-12);
}

export function cellKey(x: number, z: number): string {
  return `${Math.floor((x - 92) / CELL_WIDTH + 0.5)}_${Math.floor((z - 27.7) / CELL_DEPTH + 0.5)}`;
}
