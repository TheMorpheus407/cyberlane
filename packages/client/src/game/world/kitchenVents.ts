import type { BuildingPlace } from "./buildings/layout.ts";
import { bayPoint } from "./shopPlan.ts";

/** The copper kitchen flues use the source GLB's +Z frontage and width-normalised coordinates. */
const sockets = {
  bao: { offset: [-.3825, 1.0601, -.4172], depth: 1.0936, channel: 0 },
  "bao-corner": { offset: [-.0613, .7822, .0931], depth: .4873, channel: 1 },
} as const;

export function kitchenVents(places: readonly BuildingPlace[]) {
  return places.flatMap(p => {
    if (p.kind !== "bao" && p.kind !== "bao-corner") return [];
    const { offset, depth, channel } = sockets[p.kind];
    const [across,height,forward] = offset;
    const scale = Math.min(p.width,p.height/height,p.depth/depth);
    const [x,z] = bayPoint(p,across*scale,forward*scale);
    return [{ x, y:p.bottom+height*scale, z, channel, phase:p.x*.47+p.y }];
  });
}
