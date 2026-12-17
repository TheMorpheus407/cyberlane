import type { WorldPlan } from "../../worldPlan.ts";
import { sampleField } from "../../worldPlan.ts";
import { bayPoint } from "../shopPlan.ts";
import type { Proxy } from "./proxies.ts";

// Shopkeepers light the side of the sill facing the lane. The whole foot of each lamp must fit the verge.
export function promenadeLights(bays: Proxy[], plan: WorldPlan): Proxy[] {
  const result: Proxy[] = [];
  for (const bay of bays) {
    if (!bay.retail || bay.counter || bay.bottom > 0.8 || bay.width < 2.9) continue;
    for (const side of [-1, 1]) {
      const [x,y] = bayPoint(bay, side*(bay.width/2-0.2),bay.depth/2+0.38);
      if (sampleField(plan.walk,x,y)<0.38 || result.some(p=>Math.hypot(p.x-x,p.y-y)<3.1)) continue;
      const body = { x,y,yaw:bay.yaw,bottom:0.75,kind:"arcade-post" };
      result.push({ ...body,width:0.20,depth:0.20,height:1.09 },
        { ...body,bottom:1.84,width:0.29,depth:0.29,height:0.31,kind:"arcade-lamp" });
    }
  }
  return result;
}
