import type { KitDims, Placement } from "./placements.ts";
import { kitVolume } from "./solidFootprints.ts";
import { bayBounds, type StreetVolume } from "./shopPlan.ts";
import { Plots } from "./buildings/plots.ts";
import { hasKitModel } from "./kitDelivery.ts";

/** Flat service decks and their original surveys share street space with streamed architecture. */
export function filteredStock(plan: Placement[], buildings: StreetVolume[], dimensions: Record<string, KitDims>) {
  const occupied = new Plots();
  const accepted = new Set<Placement>();
  for (const building of buildings) occupied.add(building);
  for (const p of plan) {
    if (p.layer !== "scenery" || !p.solid || !hasKitModel(p.part) || !dimensions[p.part]) continue;
    const volume = kitVolume(p, dimensions[p.part]);
    if (occupied.available(volume,bayBounds(volume))) {
      accepted.add(p);
      occupied.add(volume);
    }
  }
  return accepted;
}
