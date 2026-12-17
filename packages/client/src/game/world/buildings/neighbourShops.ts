import { envelopes, type BuildingKind } from "./dimensions.ts";
import type { BuildingPlace } from "./layout.ts";

const shops = ["transit-booth", "overvolt", "spotless", "substation", "longwave", "holdfast", "kestrel", "kiosk", "charge"] as const;
const interchangeable: ReadonlySet<BuildingKind> = new Set(shops);

/** A landmark keeps its address. Interchangeable infill lots can use a different native frontage. */
export function neighbourShops(places: BuildingPlace[], infill: readonly BuildingPlace[]): void {
  const available = new Set(infill.filter(p => interchangeable.has(p.kind)));
  const occupied = new Map<BuildingKind, BuildingPlace[]>();
  function reserve(shop: BuildingPlace): void {
    const neighbours = occupied.get(shop.kind);
    if (neighbours) neighbours.push(shop);
    else occupied.set(shop.kind, [shop]);
  }
  for (const place of places) if (!available.has(place)) reserve(place);
  for (const site of available) {
    function distance(kind: BuildingKind): number {
      let nearest = 1;
      for (const p of occupied.get(kind) ?? []) {
        nearest = Math.min(nearest, ((p.x-site.x)/39)**2 + ((p.y-site.y)/24)**2);
      }
      return nearest;
    }
    let best = distance(site.kind);
    let replacement: BuildingPlace | undefined;
    for (const candidate of shops) {
      if (best >= 1) break;
      const [w,d,h] = envelopes[candidate];
      const scale = Math.min(site.width/w, site.depth/d, site.height/h);
      // Keep a full-sized shop against its pavement even on a narrow plot.
      if (scale < .66 || scale > 1.34 || w*scale*d*scale < .76*site.width*site.depth) continue;
      const next = distance(candidate);
      if (next > best) {
        best = next;
        replacement = {...site, kind:candidate, width:w*scale, depth:d*scale, height:h*scale};
      }
    }
    if (replacement) Object.assign(site, replacement);
    reserve(site);
  }
}
