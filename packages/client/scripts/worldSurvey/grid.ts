import { cellAt, nearestNavCell, type Grid } from "@cyberlane/sim";
import type { MapData } from "@cyberlane/protocol";
import type { SurveyRoute } from "./routes.ts";

/** Adjacent fields overlap even at the narrow side of the 19 m perspective footprint. */
export function surveyGrid(map: MapData): SurveyRoute[] {
  const rows = Math.ceil(map.height / 10), cols = Math.ceil(map.width / 14);
  return Array.from({ length: rows }, (_, j) => ({
    name: "row-" + String(j).padStart(2, "0"),
    poses: Array.from({ length: cols }, (_, i) => [(i + 0.5) * map.width / cols, (j + 0.5) * map.height / rows]),
  }));
}

export function subjectPosition(grid: Grid, x: number, z: number): { x: number; y: number } {
  // The tour crosses structure centres. The near side of the structure keeps the actor in view.
  const y = z + 1.25;
  if (grid.nav[cellAt(grid, x, y)]) return { x, y };
  const cell = nearestNavCell(grid, x, y, x, y + 5, grid.rows);
  if (cell < 0) throw new Error("No walkable ground near survey subject");
  return { x: (cell % grid.cols + 0.5) * grid.cell, y: (Math.floor(cell / grid.cols) + 0.5) * grid.cell };
}
