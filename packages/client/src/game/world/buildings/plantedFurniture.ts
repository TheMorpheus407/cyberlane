import type { BuildingPlace } from "./layout.ts";

const forms = ["planter","planter-hazel","planter-rain"] as const;

/** The three independently grown troughs share the surveyed installation envelope.
 * Prefer the form furthest from another instance in the same row. */
export function plantedFurniture(places: BuildingPlace[]): void {
  const planted: BuildingPlace[] = [];
  for (const place of places) {
    if (place.kind !== "planter") continue;
    const offset = Math.abs(Math.round(place.x*7 + place.y*13)) % forms.length;
    let clearance = -1;
    for (let i=0; i<forms.length; i++) {
      const kind = forms[(offset+i)%forms.length];
      let nearest = Infinity;
      for (const other of planted) if (other.kind === kind) {
        nearest = Math.min(nearest,(place.x-other.x)**2+(place.y-other.y)**2);
      }
      if (nearest > clearance) { clearance=nearest; place.kind=kind; }
    }
    planted.push(place);
  }
}
