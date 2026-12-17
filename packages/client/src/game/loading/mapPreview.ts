// The map on the loading screen: the minimap's ground, lanes, cover and bases with every structure standing, all of
// it in sight.
import type { MapData } from "@cyberlane/protocol";
import type { FogField } from "../fog.ts";
import { MinimapCanvas } from "../hud/minimapCanvas.ts";
import type { MinimapModel } from "../hud/minimapModel.ts";
import type { Nav } from "../nav.ts";

const WIDTH = 280;

export function paintMapPreview(canvas: HTMLCanvasElement, map: MapData, grid: Nav["grid"], fog: FogField): void {
  canvas.width = WIDTH;
  canvas.height = Math.round((WIDTH * map.height) / map.width);
  const model: MinimapModel = {
    structures: map.structures.map((s) => ({ x: s.x, y: s.y, team: s.team, status: "up" as const, kind: s.kind })),
    places: [],
    things: [],
    drones: [],
    operatives: [],
    self: null,
    footprint: [],
    activePings: [],
    rings: [],
  };
  new MinimapCanvas(canvas, map, grid, fog).draw(model, new Float32Array(fog.value.length).fill(1));
}
