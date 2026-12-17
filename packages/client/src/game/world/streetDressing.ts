// What the world view places on the bank besides the kit's own plan: the buildings and furniture of the upper city,
// the lower city, the quay lanterns, the street pieces of streetSigns.ts, and the bodies that need a foundation.
// Shared by worldView.ts and the ground audit, so the audit measures exactly what is drawn.
import type { MapData } from "@cyberlane/protocol";
import type { KitDims, WorldPlan } from "../worldPlan.ts";
import { buildingPlaces, type BuildingPlace } from "./buildings/layout.ts";
import { lowerCityPlaces } from "./buildings/lowerCity.ts";
import { openDrop, overDrop } from "./drawnGround.ts";
import { exactDistance } from "./fields.ts";
import { lampSites, type LampSite } from "./lampSites.ts";
import type { Placement } from "./placements.ts";
import { shopPlan, type StreetVolume } from "./shopPlan.ts";
import { kitVolume, sceneryGrid } from "./solidFootprints.ts";
import { streetSignPlacements } from "./streetSigns.ts";
import { isMachine, penetration, settleStreetKit, type Settled } from "./streetClearance.ts";
import { isStreetFurniture } from "./buildings/lodFiles.ts";

/** How deep a lantern stood in a shop front or kit before the delivered scene left it out (it counts the lanterns' colours). */
const OLD_TOUCH = 0.3;
/** How deep a house of a row may stand in a shop front that was set into the row. */
const FRONT_TOUCH = 0.5;
/** A sign hangs on a body within this distance of its own box. */
const SIGN_REACH = 0.2;

export interface StreetDressing {
  streetscape: BuildingPlace[];
  lowerCity: BuildingPlace[];
  lanterns: LampSite[];
  signs: Placement[];
  /** Everything of the upper city that stands on a retaining foundation where it has no deck under it. */
  footed: (StreetVolume & { bottom: number })[];
}

/**
 * A house or a bench shows its front (local +Z) to the street it stands at. One laid out with its back to the nearer
 * walkable ground (a metre behind it, more than half a metre nearer than what lies before its front) is turned
 * round on its plot: the footprint stays, the face changes sides.
 */
export function facingTheStreet<T extends StreetVolume>(map: MapData, b: T): T {
  const ahead = b.depth / 2 + 1, fx = Math.sin(b.yaw), fy = Math.cos(b.yaw);
  const front = exactDistance(map, b.x + fx * ahead, b.y + fy * ahead);
  const back = exactDistance(map, b.x - fx * ahead, b.y - fy * ahead);
  return front > back + 0.5 && back < 1.5 ? { ...b, yaw: b.yaw + Math.PI } : b;
}

/** `report` collects what the clearance pass moved or left out. */
export function streetDressing(map: MapData, plan: WorldPlan, kit: Record<string, KitDims>, report?: Settled[]): StreetDressing {
  const open = openDrop(map);
  const placed = buildingPlaces(map, plan, kit, shopPlan(map, plan, kit)).map(b => facingTheStreet(map, b));
  const lowerCity = lowerCityPlaces(map, placed);
  // A lantern stands on the deck: none where the deck is open.
  const lit = lampSites(sceneryGrid(map), plan.placements, placed).filter(l => !overDrop(open, l));
  const signs = streetSignPlacements(map, kit, placed, lowerCity, lit, plan.placements);
  const kitBodies = plan.placements.flatMap(p => (p.layer === "base" || p.layer === "camp") && p.solid && kit[p.part]
    ? [{ ...kitVolume(p, kit[p.part]), bottom: p.elev }] : []);
  const fronts = signs.flatMap(p => (p.part === "base_shop_bay" || p.part.startsWith("hero_")) && kit[p.part] ? [kitVolume(p, kit[p.part])] : []);
  // The bottom lane's shop fronts are set into its row of houses: a house of the row that stands more than half a
  // metre inside such a front (a kiosk in the middle of a shop window) gives way to it.
  const besideFronts = (v: StreetVolume): boolean => fronts.every(front => penetration(v, front) <= FRONT_TOUCH);
  const housed = placed.filter(b => isStreetFurniture(b.kind) || besideFronts(b));
  // A sign that hung on a house that gave way, or on a camp's machine (the salvage winch is no shop front: a brand
  // sign there stands in its motor block), and on nothing else that stayed, goes with it. The signs keep their order
  // and the others their places.
  const gone = placed.filter(b => !isStreetFurniture(b.kind) && (!housed.includes(b) || isMachine(b.kind)));
  const hangsOn = (sign: Placement, body: StreetVolume): boolean => {
    const box = kitVolume(sign, kit[sign.part]);
    return penetration({ ...box, width: box.width + 2 * SIGN_REACH, depth: box.depth + 2 * SIGN_REACH }, body) > 0;
  };
  const hung = signs.filter(p => !p.part.startsWith("sign_") || !kit[p.part] || !gone.some(b => hangsOn(p, b))
    || [...housed.filter(b => !isMachine(b.kind)), ...fronts].some(b => hangsOn(p, b)));
  // The scene alternates the quay lanterns between sodium amber and cobalt in their order (dump_scene.ts LAMPS). Each
  // keeps the colour it had in the accepted scene, where the lanterns 0.3 m inside a shop front or the camps'
  // and base's kit were left out before they were counted: one the clearance pass moves or leaves out changes no other's.
  let counted = 0;
  const toned = lit.map(l => ({ ...l, tone: ([...kitBodies, ...fronts].every(b => penetration(l, b) <= OLD_TOUCH) ? counted++ : counted) % 2 }));
  // Benches, planters, vans, kiosks, lanterns and the street pieces were laid out by rules that did not see each other,
  // the kerbs, the shop fronts, the base's shop bay or the camps' kit: they meet in one clearance pass.
  const { streetscape, lanterns, pieces } = settleStreetKit(map, plan.placements, kit, { streetscape: housed, lanterns: toned, pieces: hung }, report);
  return { streetscape, lowerCity, lanterns, signs: pieces, footed: [...streetscape, ...kitBodies] };
}
