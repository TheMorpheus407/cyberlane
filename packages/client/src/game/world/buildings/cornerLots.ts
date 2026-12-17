import type { MapData } from "@cyberlane/protocol";
import type { WorldPlan } from "../../worldPlan.ts";
import { envelopes } from "./dimensions.ts";
import { StreetEdge } from "./edges.ts";
import type { PlaceOnPlot } from "./streetside.ts";

/** Signed corners terminate the long rows at a lane junction or on the closed shoulder of a yard. */
export function cornerLots(map: MapData,plan: WorldPlan,add: PlaceOnPlot): void {
  const streets = plan.loops.map(loop => new StreetEdge(loop));
  type Kind = "bao-corner" | "bao-arcade" | "credence-gallery" | "overvolt" | "kestrel-garage" | "wash-terrace" | "vehicle" | "longwave-arcade";
  function anchor(x: number,y: number,kind: Kind,rate = 1,front = 1,face?: number): boolean {
    const [w,d,h] = envelopes[kind];
    const options = [];
    for (const edge of streets) {
      const count = Math.ceil(edge.length/1.8);
      for (let i=0;i<count;i++) {
        const at = (i+.5)*edge.length/count, centre = edge.at(at);
        if (Math.hypot(centre.x-x,centre.y-y)>11) continue;
        const f = edge.frame(at,w*rate);
        if (f.ny*front < .28) continue;
        const offset = 0.54 + d * rate / 2 + Math.max(0, -f.ny) * h * rate * 0.63;
        const site = {x:f.x-f.nx*offset,y:f.y-f.ny*offset,yaw:face ?? f.yaw};
        options.push({site,score:Math.hypot(f.x-x,f.y-y) + .8*(1-front*f.ny)});
      }
    }
    options.sort((a,b) => a.score-b.score);
    return options.some(c=>add(c.site,kind,1.8,rate));
  }
  for (const yard of map.camps.filter(c => c.type === "discs")) {
    const out = yard.side === "A" ? -1 : 1;
    // Place warm glowing bao-corner on the upper-left (Team A) / upper-right (Team B) entrance shoulder
    // so warm lantern light washes directly down the curved alley mouth into the wash court (matching target_camp.jpg)
    // while keeping it the sole food storefront within 12 m (required by frontageRows.test.ts).
    let placedWest = false;
    for (const scale of [0.84, 0.78, 0.72]) {
      if (add({ x: yard.x + out * 5.8, y: yard.y - 5.4, yaw: -out * 0.28 }, "bao-corner", 1.8, scale)) {
        placedWest = true;
        break;
      }
    }
    if (placedWest) continue;
    const shoulder = yard.side === "A" ? 1 : -1;
    if (add({ x: yard.x + shoulder * 5.3, y: yard.y - 7.2, yaw: -shoulder * 0.24 }, "bao-corner", 1.2, 0.93)) continue;
    const x = yard.x + out * 5.2, y = yard.y - 4.3;
    const kitchen: PlaceOnPlot = (p, kind, travel, scale) =>
      Math.hypot(p.x - yard.x, p.y - yard.y) + travel < 12 && add(p, kind, travel, scale);
    const inward = yard.side === "A" ? 1 : -1;
    // The kitchen has two counters. Keep its windows facing into the circular yard on either shoulder.
    for (const scale of [.93, .83, .75]) {
      let built = false;
      for (const mirror of [1, -1]) for (const height of [-1, 1]) {
        if (built) break;
        const px = yard.x - inward * mirror * 7, py = yard.y + height * 6;
        built = kitchen({ x: px, y: py, yaw: Math.atan2(yard.x - px, yard.y - py) }, "bao-corner", 1.3, scale);
      }
      if (built || anchor(x, y, "bao-corner", scale, 1, -.24)) break;
    }
  }
  for (const lane of map.lanes.filter(l => l.id === "bottom")) {
    const c = lane.waypoints[Math.floor(lane.waypoints.length/2)];
    // Frame bottom-lane mid transit avenue (05-team-fight) with warm-interior flagship arcades:
    // UNCLE BAO'S noodle arcade on the west corner, CREDENCE gallery on the east corner, plus pit-side overvolt backing.
    if (!anchor(c.x-10.8,c.y-9,"bao-arcade",.86)) anchor(c.x-10.8,c.y-9,"kestrel-garage",.94);
    if (!anchor(c.x+10.8,c.y-9,"credence-gallery",.80,1,0)) anchor(c.x+10.8,c.y-9,"longwave-arcade",.78,1,0);
    anchor(c.x-11.2,c.y-14.5,"overvolt",.92,-1);
  }
  for (const n of map.structures.filter(s => s.kind === "outer")) {
    const sign = n.team === "A" ? 1 : -1;
    const bottom = n.lane === "bottom", front = bottom ? -1 : 1;
    // Frame the north side of each outer Defense Node with a rich lit shopfront instead of twin parked vans.
    anchor(n.x + sign * 2.2, n.y - front * 6, bottom ? "bao-corner" : "kestrel-garage", 1, front);
    anchor(n.x + sign * 11.4, n.y - front * 6, bottom ? "longwave-arcade" : "wash-terrace", 0.96, front);
  }
  for (const lane of map.lanes) {
    const c = lane.waypoints[Math.floor((lane.waypoints.length-1)/2)];
    const front = lane.id === "bottom" ? -1 : 1;
    if (map.lanes.length>1) anchor(c.x+13,c.y-front*6,"wash-terrace",1,front);
    else {
      anchor(map.width*.50,c.y-5.5,"wash-terrace");
      anchor(map.width*.31,c.y-6,"bao-corner");
      anchor(map.width*.69,c.y-5.5,"wash-terrace");
    }
  }
}
