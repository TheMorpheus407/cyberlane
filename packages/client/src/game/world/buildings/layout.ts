import type { MapData } from "@cyberlane/protocol";
import type { KitDims, WorldPlan } from "../../worldPlan.ts";
import { furniturePlan } from "../furniturePlan.ts";
import { commercialBays } from "../plates/commercial.ts";
import { yardLandmarks } from "../plates/landmarks.ts";
import { bayBounds, type ShopBay, type StreetVolume } from "../shopPlan.ts";
import { ROOF_Y } from "../fields.ts";
import { fitSolid, kitVolume, sceneryGrid } from "../solidFootprints.ts";
import { Plots } from "./plots.ts";
import { washCourtShops, forecourtFurniture } from "./streetside.ts";
import { frontageRows } from "./frontageRows.ts";
import { cornerLots } from "./cornerLots.ts";
import { blockCourts } from "./blockCourts.ts";
import { plantedFurniture } from "./plantedFurniture.ts";
import { residentialLots } from "./residences.ts";
import { neighbourShops } from "./neighbourShops.ts";
import { heritageCorner,interiorLots } from "./interiorLots.ts";
import { objectiveLandmarkPlaces } from "./objectiveLandmarks.ts";
import { envelopes,isPocketKind,type BuildingKind } from "./dimensions.ts";
import { boxInOverlook, southOverlook } from "../overlook.ts";
import { openDrop, overDrop } from "../drawnGround.ts";
import { isStreetFurniture } from "./lodFiles.ts";
export type { BuildingKind } from "./dimensions.ts";

export interface BuildingPlace extends StreetVolume { kind: BuildingKind; bottom: number }
type Site = Pick<StreetVolume,"x" | "y" | "yaw">;

export function buildingPlaces(map: MapData, plan: WorldPlan, kit: Record<string, KitDims>, shops: ShopBay[]): BuildingPlace[] {
  const grid = sceneryGrid(map);
  const places: BuildingPlace[] = [];
  const taken = new Plots();
  const overlook = southOverlook(map);
  for (const p of plan.placements) {
    if (p.solid && p.layer !== "scenery" && kit[p.part]) taken.add(kitVolume(p,kit[p.part]));
  }

  // Keep tall foreground roofs strictly south of every wash-court camp pit (e.g. 01 / SPOTLESS) so the
  // southern pit wall and camp stencil read 100% unobstructed at the 52 deg match camera.
  const discCamps = map.camps.filter(c => c.type === "discs");
  const tanPitch = Math.tan((52 * Math.PI) / 180);
  function blocksCampSouth(b: { x: number; y: number; width: number; depth: number; height: number; bottom: number }): boolean {
    if (b.height <= 2.05) return false;
    for (const c of discCamps) {
      if (b.y <= c.y + 2.0 || b.y > c.y + 12.2) continue;
      if (Math.abs(b.x - c.x) > 6.0 + b.width * 0.28) continue;
      const northFace = b.y - b.depth * 0.5;
      const projNorth = northFace - (b.bottom + b.height) / tanPitch;
      if (projNorth < c.y + 6.25) return true;
    }
    return false;
  }

  function add(site: Site, kind: BuildingKind, travel = 2, scale = 1, exterior = 0): boolean {
    if (kind==="vehicle") {
      const vehicles = places.filter(p=>p.kind==="vehicle" || p.kind==="market-hauler");
      const nearest = vehicles.reduce<BuildingPlace | undefined>((a,p) => !a ||
        Math.hypot(site.x-p.x,site.y-p.y)<Math.hypot(site.x-a.x,site.y-a.y) ? p : a,undefined);
      if (nearest?.kind==="vehicle") kind="market-hauler";
    }
    if (isPocketKind(kind) && places.some(p=>p.kind===kind && Math.hypot(site.x-p.x,site.y-p.y)<16+travel)) return false;
    if ((kind==="bao" || kind==="bao-arcade" || kind==="canteen-window") &&
      (places.some(p=>p.kind==="bao-corner" && Math.hypot(site.x-p.x,site.y-p.y)<19+travel)
        || discCamps.some(c=>Math.hypot(site.x-c.x,site.y-c.y)<13+travel))) return false;
    const [width, depth, height] = envelopes[kind];
    const placed = fitSolid(grid, { x: site.x, y: site.y, yaw: site.yaw, kind,
      width: width * scale, depth: depth * scale, height: height * scale, bottom: ROOF_Y }, travel, b => {
      const a = bayBounds(b);
      if (blocksCampSouth(b)) return false;
      return a.left >= -exterior && a.top >= 0 && a.right <= map.width+exterior && a.bottom <= map.height && taken.available(b,a);
    });
    if (placed) {
      taken.add(placed);
      places.push(placed);
    }
    return placed !== null;
  }

  // Frame the north and south-west rims of each starting base with dense architecture while keeping deg 48°..88° clear
  // for the illuminated SHOP storefront (base_shop_bay at 54°) and open skyline overlook over the western/eastern rail.
  for (const base of map.bases) {
    const direction = base.team === "A" ? -1 : 1;
    function quay(degrees: number, kind: BuildingKind, scale: number): void {
      const angle = direction * degrees * Math.PI / 180;
      const radius = base.r + 0.48 + envelopes[kind][1] * scale / 2;
      const site = { x: base.x + Math.sin(angle) * radius, y: base.y - Math.cos(angle) * radius, yaw: -angle };
      add(site, kind, 2.5, scale, 3.5);
    }
    quay(-4, "credence", 1.0);
    quay(22, "credence-gallery", 1.04);
    quay(-34, "longwave", 0.98);
    // Low rail planters keep the open skyline overlooks dressed without blocking the skyline towers behind the railing.
    quay(44, "planter-rain", 0.92);
    quay(72, "planter-rain", 0.92);
    // Off-screen west-south-west / south-east base rims carry dense architecture with exterior=3.5
    // while keeping deg 37°..84° open for base_shop_bay (59°) and both glowing skyline overlooks.
    quay(96, "rail-terrace", 1.02);
    quay(124, "credence-bourse", 1.02);
    quay(152, "longwave-arcade", 0.96);
    quay(-146, "bao-arcade", 0.96);
    quay(-54, "kiosk", 0.95);
  }
  cornerLots(map,plan,add);
  objectiveLandmarkPlaces(map,add);
  washCourtShops(map,add,places);
  for (const s of yardLandmarks(map, plan)) {
    const kind = s.counter === "charge" ? "charge" : s.counter === "salvage" ? "holdfast"
      : s.retail ?? "holdfast";
    add(s, kind, 4, s.width / 4.8);
  }
  const brandFamily = (k: BuildingKind): string =>
    k.startsWith("kestrel") ? "kestrel" : k.startsWith("longwave") ? "longwave"
      : k === "holdfast" || k === "service-row" || k === "charge" ? "holdfast"
      : k.startsWith("bao") || k === "canteen-window" ? "bao" : k;
  const nearby = (s: Pick<Site,"x" | "y">,kind: BuildingKind,r: number) =>
    places.some(p => brandFamily(p.kind) === brandFamily(kind) && (p.x-s.x)**2+(p.y-s.y)**2 < r*r);
  for (const s of commercialBays(map,plan)) {
    const pick = s.retail ?? "kestrel";
    if (!nearby(s, pick, 18)) add(s, pick, 2);
  }
  // Lay continuous shopfront rows along the lanes BEFORE parking forecourt furniture and service vans,
  // so prime north frontage holds lit facades instead of dead gaps behind Defense Nodes.
  const firstInfill = places.length;
  frontageRows(map,plan,add,places);
  const infill = places.slice(firstInfill);
  forecourtFurniture(map,plan,add);
  for (const s of shops) {
    if (!nearby(s,s.brand,12)) add(s,s.brand,.5);
  }
  heritageCorner(map,add);
  blockCourts(map,add);
  interiorLots(map,places,add);
  // A van needs more room than the bench its site was laid out with: it may look further for a free plot.
  for (const s of furniturePlan(map, plan, kit, shops)) add(s, s.kind === "truck" ? "vehicle" : s.kind, s.kind === "truck" ? 3 : .5);
  plantedFurniture(places);
  residentialLots(places,envelopes);
  neighbourShops(places, infill);
  // Nothing of the upper city stands in the opening over the lower promenade. The buildings are planned as if the
  // opening were not there and then left out, so that the rest of the map is laid out exactly as without it.
  // Furniture stands on the deck, so none where the deck is open beside a base; buildings there get a foundation.
  const open = openDrop(map);
  return places.filter(p => !boxInOverlook(overlook, bayBounds(p)) && !(isStreetFurniture(p.kind) && overDrop(open, p)));
}
