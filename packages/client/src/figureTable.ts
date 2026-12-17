// The Operative figures' runtime table (art/models/operatives/operatives_table.json, written by
// the model pipeline): display names, heights, run speeds, spring chains, clip lengths and markers.
import table from "../../../art/models/operatives/operatives_table.json" with { type: "json" };
import type { FigureTable } from "./game/figures.ts";

export const FIGURE_TABLE = table as unknown as FigureTable;

/** The display name of a figure (its handle), or the id in capitals. */
export function figureLabel(id: string): string {
  return FIGURE_TABLE.figures[id]?.label ?? id.toUpperCase();
}
