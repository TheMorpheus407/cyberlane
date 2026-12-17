import type { MapData } from "@cyberlane/protocol";
import type { WorldPlan } from "../../worldPlan.ts";
import { envelopes,isPocketKind, type BuildingKind } from "./dimensions.ts";
import { StreetEdge, streetDistrict } from "./edges.ts";
import type { PlaceOnPlot } from "./streetside.ts";
import {openBay} from "./catalog.ts";
import type {BuildingPlace} from "./layout.ts";

const mainStreet = ["longwave-arcade","bao-arcade","market-hall","service-row","rail-terrace"] as const;
const sideStreet = ["service-row","rail-terrace","market-hall","bao-arcade","longwave-arcade"] as const;
const smallShops = ["kestrel","longwave","charge","holdfast","overvolt","transit-booth","spotless","bao"] as const;
const pocketShops = ["canteen-window","stair-hall","parcel-window","meter-room","cooler-booth","parts-locker"] as const;

function neighbouringFacade(x: number,y: number,reach: number,buildings: readonly BuildingPlace[]): boolean {
  for (const p of buildings) {
    if (isPocketKind(p.kind) || ["bench","planter","planter-hazel","planter-rain","vehicle","market-hauler"].includes(p.kind)) continue;
    const dx = x-p.x, dz = y-p.y, c = Math.cos(p.yaw), s = Math.sin(p.yaw);
    const across = Math.max(0,Math.abs(dx*c-dz*s)-p.width/2);
    const forward = Math.max(0,Math.abs(dx*s+dz*c)-p.depth/2);
    if (Math.hypot(across,forward)<=reach) return true;
  }
  return false;
}

export function frontageRows(map: MapData, plan: WorldPlan, add: PlaceOnPlot, buildings: readonly BuildingPlace[]) {
  const edges = plan.loops.map(loop => new StreetEdge(loop));
  function brandFamily(k: BuildingKind): string {
    if (k.startsWith("kestrel")) return "kestrel";
    if (k.startsWith("longwave")) return "longwave";
    if (k === "holdfast" || k === "service-row" || k === "charge") return "holdfast";
    return k;
  }
  function onBaseOverlook(x: number, y: number): boolean {
    for (const base of map.bases) {
      const side = base.team === "A" ? -1 : 1;
      const dx = (x - base.x) * side;
      const dy = y - base.y;
      const r = Math.hypot(dx, dy);
      if (r < base.r - 1.5 || r > base.r + 7.5) continue;
      const ang = Math.atan2(dx, -dy);
      // Reserve deg 24°..86° for the open skyline overlooks (24°..51° and 67°..86°) and the hero SHOP bay (59°).
      if (ang > 0.42 && ang < 1.50) return true;
    }
    return false;
  }
  function install(edge: StreetEdge, pos: number, kind: BuildingKind, scale: number, gap: number, tag = ""): boolean {
    const [w,d,h] = envelopes[kind];
    const frame = edge.frame(pos,w*scale);
    if (onBaseOverlook(frame.x, frame.y)) return false;
    // Along the near side of a street, retain sight over the parapet to units on the far side of the shop.
    // On Backstreet's wide southern curb, pull low urban sheds/kiosks (h <= 3.6 m) closer behind the curb so the
    // southern edge reads dressed and solid below combat sightlines rather than as an empty dark void.
    const backstreetLowSouth = map.id === "backstreet" && tag === "lane" && frame.ny < -0.35 && h * scale <= 3.65;
    const sight = Math.max(0, -frame.ny) * (h * scale * (backstreetLowSouth ? 0.22 : 0.46));
    const northLane = tag === "lane" && frame.ny > 0.35;
    for (const offset of [0,.45,1.0]) {
      // Pull north-facing lane shopfronts closer to the far curb so lit ground-floor windows sit inside the match camera.
      const setback = (northLane ? 0.52 : 0.64) + d*scale/2 + sight + gap + offset;
      const site = { x: frame.x-setback*frame.nx,y:frame.y-setback*frame.ny,yaw:frame.yaw };
      const small = isPocketKind(kind);
      const isFurn = kind === "planter-rain" || kind === "planter-hazel" || kind === "planter" || kind === "bench";
      const distance = isFurn ? 3.6 : small ? 9 : w>7 ? 16 : 10;
      const fam = brandFamily(kind);
      if (buildings.some(p => (p.kind===kind || (w > 7 && brandFamily(p.kind)===fam)) && Math.hypot(site.x-p.x,site.y-p.y)<distance)) continue;
      if (small) {
        const attach = neighbouringFacade(site.x,site.y,w*scale*.5+.65,buildings);
        if (!attach && !openBay(kind)) continue;
        const interval = attach ? 4.1 : 9.2;
        if (buildings.some(p=>isPocketKind(p.kind) && Math.hypot(site.x-p.x,site.y-p.y)<interval)) continue;
      }
      if (add(site,kind,0,scale)) return true;
    }
    return false;
  }
  // Reserve long frontages before placing anything that could split a continuous shop row into small lots.
  for (let pass = 0; pass < 3; pass++) for (const [block,edge] of edges.entries()) {
    const pitch = [9.85,4.3,2.15][pass], count = Math.max(1,Math.floor(edge.length/pitch));
    for (let i = 0; i < count; i++) {
      const pos = (i+.5)*edge.length/count;
      const frame = edge.frame(pos,pitch);
      const tag = streetDistrict(map,frame.x,frame.y);
      const north = frame.y < map.height/2;
      const district = Math.floor(frame.x/25) + (north ? 3 : 0) + block;
      const scale = [1,.96,.95][pass];
      const candidates: readonly BuildingKind[] = pass === 0 ? tag === "lane" ? mainStreet : sideStreet :
        pass === 1 ? smallShops : pocketShops;
      const first = (i*11 + district + Math.floor(i/4))%candidates.length;
      let fitted = false;
      for (let j = 0; j < candidates.length; j++) {
        const kind = candidates[(first+j)%candidates.length];
        if (install(edge,pos,kind,scale,pass === 1 ? .09 : 0, tag)) {fitted=true;break;}
      }
      // The small ramp landings provide seats and planted troughs for the adjacent counters; lane gaps take low planters.
      if (!fitted && pass === 2 && tag === "link" && !install(edge, pos, "bench", .94, .12)) {
        install(edge, pos, "planter-rain", .9, .08);
      } else if (!fitted && pass === 2 && (tag === "lane" || tag === "trench" || tag === "alley" || tag === "pit" || tag === "pocket")) {
        if (!install(edge, pos, "planter-rain", .92, .08)) install(edge, pos, "bench", .92, .08);
      }
      // The two short ramps have wedge-shaped shoulders. A staggered service desk can occupy
      // the deep end of a shoulder without hanging a building across the thin end.
      if (!fitted && pass===1 && tag==="link") {
        for (const offset of [-1.3,1.3]) {
          if (install(edge,pos+offset,"overvolt",.91,0) || install(edge,pos+offset,"kiosk",.94,.04)) break;
        }
      }
    }
  }
}
