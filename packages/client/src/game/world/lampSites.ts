import { isWallRun } from "./edgeStock.ts";
import { cityLevels } from "./buildings/lowerCity.ts";
import { Plots } from "./buildings/plots.ts";
import { bayBounds, type StreetVolume } from "./shopPlan.ts";
import { occupiedCells, type SceneryGrid } from "./solidFootprints.ts";
import type { Placement } from "./placements.ts";

export interface LampSite extends StreetVolume {
  bottom: number;
  amber: boolean;
  /** Which of its two colours the scene gives it (dump_scene.ts LAMPS: 0 sodium amber, 1 cobalt), fixed by streetDressing.ts. */
  tone?: number;
}

/** Mount on the closed bank behind the wall casting so poles never embed in barrier caps, dressing both far and near curbs. */
export function lampSites(grid: SceneryGrid, walls: readonly Placement[], buildings: readonly StreetVolume[]): LampSite[] {
  const occupied = new Plots();
  for (const building of buildings) occupied.add(building);
  const sites: LampSite[] = [];
  for (const p of walls) {
    if (!isWallRun(p)) continue;
    const seed = Math.abs(Math.sin(p.x * 15.13 + p.y * 27.53) * 1397.11) % 1;
    const spacing = 7.4 + seed * 4.6;
    const c = Math.cos(p.yaw), s = Math.sin(p.yaw);
    // Stand clearly behind the wall casting (~0.78 m setback) so lanterns never intersect wall caps or corner posts.
    const x = p.x - s * 0.78 + c * 0.35 * p.sx, y = p.y - c * 0.78 - s * 0.35 * p.sx;
    if (sites.some(l => (l.x - x) ** 2 + (l.y - y) ** 2 < spacing * spacing)) continue;
    const volume = {
      x, y, width: 0.44, depth: 0.44, yaw: p.yaw,
      height: 1.65 + seed * 0.55,
      // On the deck behind the casting, whatever the casting's own height.
      bottom: cityLevels.deck,
      // Prefer warm amber streetlamps (~86%) so near curbs, railings, and planters catch warm golden light like the targets.
      amber: seed > 0.14,
    };
    if (occupiedCells(grid, volume).length || !occupied.available(volume, bayBounds(volume))) continue;
    sites.push(volume);
  }
  return sites;
}
