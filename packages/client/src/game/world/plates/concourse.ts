import type { MapData } from "@cyberlane/protocol";
import { sampleField, type WorldPlan } from "../../worldPlan.ts";
import type { StreetProp } from "../furniturePlan.ts";
import { bayPoint } from "../shopPlan.ts";
import type { Proxy } from "./proxies.ts";

// The glazed arrivals hall projects out from the north bank. Only its abutments meet the ground.
export function concourses(map: MapData, plan: WorldPlan): Proxy[] {
  return map.bases.flatMap(base => {
    const outward = base.team === "A" ? -1 : 1;
    const x = base.x + outward * 1.4, front = base.y - 7.55;
    const width = 9.65, yaw = outward * 0.10;
    const box = (px: number, z: number, w: number, depth: number, bottom: number, height: number, kind: string): Proxy =>
      ({ x: px, y: z, width: w, depth, yaw, bottom, height, kind });
    const wings: Proxy[] = [];
    for (const side of [-1, 1]) {
      const px = x + side * 3.6;
      let bank = front;
      while (bank > 0 && sampleField(plan.walk, px, bank) < 1.65) bank -= 0.25;
      wings.push(box(px, bank, 1.35, 1.55, 0, 6.1, "concourse-pier"));
      wings.push({ ...box(px, (bank + front) / 2, 1.45, front - bank, 3.26, 2.76, "concourse-wing"), yaw: 0 });
    }
    return [
      ...wings,
      box(x - outward * 6.82, front - 0.64, 4.75, 3.55, 3.18, 0.29, "concourse-dock"),
      box(x, front, width + 0.65, 3.12, 3.18, 0.29, "concourse-beam"),
      box(x, front - 0.46, width, 1.9, 3.47, 2.65, "concourse-hall"),
      box(x, front - 0.40, width + 0.18, 2.32, 6.12, 0.15, "concourse-beam"),
    ];
  });
}

export function concourseFurniture(volumes: Proxy[]): StreetProp[] {
  const props: StreetProp[] = [];
  for (const bay of volumes) {
    if (bay.kind === "concourse-dock") {
      props.push({ ...bay, kind: "truck", yaw: bay.yaw + 1.12, elevation: bay.bottom + bay.height });
    }
    if (bay.kind !== "concourse-hall") continue;
    for (const side of [-1, 1]) {
      const [x, y] = bayPoint(bay, side * (bay.width / 2 - 1.05), bay.depth / 2 + 0.51);
      props.push({ x, y, yaw: bay.yaw, width: 2.06, depth: 0.91, height: 1.16, kind: "planter", elevation: bay.bottom });
    }
  }
  return props;
}
