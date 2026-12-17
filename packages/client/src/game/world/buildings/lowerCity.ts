import type { MapData } from "@cyberlane/protocol";
import type { BuildingPlace } from "./layout.ts";
import { seededRandom } from "../random.ts";
import { envelopes, type BuildingKind } from "./dimensions.ts";
import { ROOF_Y } from "../fields.ts";

/**
 * The gallery has its own pavement halfway down the retaining wall. The deck is the bank's top, where every building,
 * lamp and bench of the upper city stands (they are placed at the kit roof's height).
 */
export const cityLevels = { deck: ROOF_Y, gallery: -4.2, street: -12, galleryDepth: 7.1 } as const;

export function lowerCityPlaces(map: Pick<MapData,"width" | "height">,
  upperStreet: readonly BuildingPlace[] = []): BuildingPlace[] {
  const random = seededRandom(map.width * 733 + map.height);
  const places: BuildingPlace[] = [];
  const galleries = ["rail-terrace","longwave-arcade","wash-terrace","service-row","market-hall","bao-arcade",
    "kestrel-garage","bao-corner","longwave","holdfast","kestrel","spotless","courtyard-west","trades-house"] as const;
  const blocks = ["courtyard","rail-terrace","tenement","wash-terrace","service-row","market-hall",
    "brass-walkup","laundry-roof","trades-house","courtyard-west","substation","charge","holdfast",
    "kestrel-garage","longwave-arcade","bao-arcade"] as const;
  const used = new Map<BuildingKind,BuildingPlace[]>();
  function reserve(place: BuildingPlace): void {
    const neighbours = used.get(place.kind);
    if (neighbours) neighbours.push(place);
    else used.set(place.kind, [place]);
  }
  // Looking over the quay shows the inner street and both outer terraces in the same frame.
  for (const place of upperStreet) {
    if (Math.min(place.x, map.width - place.x) < 46 || Math.min(place.y, map.height - place.y) < 33) reserve(place);
  }
  function street(length: number, edge: (along: number, setback: number) => [number,number], yaw: number, endStreet: boolean, skylineFacingInward = true, sideOverlook = false): void {
    for (let row = 0; row < 2; row++) {
      const types = row ? blocks : galleries;
      // Face outer skyline towers and side-overlook galleries inward toward the base overlooks
      // while staying strictly on their surveyed gallery (cityLevels.gallery) and street (cityLevels.street) decks.
      const bottom = row ? cityLevels.street : cityLevels.gallery;
      const baseRowYaw = (row || sideOverlook) && skylineFacingInward ? yaw + Math.PI : yaw;
      // The side galleries turn each corner and meet the end rows at their party walls.
      const corner = endStreet ? 0 : row ? cityLevels.galleryDepth+7.2 : cityLevels.galleryDepth;
      const end = length + corner - 0.22;
      for (let start = -corner+0.22; end-start > 4;) {
        const offset = Math.floor(random()*types.length);
        const nearMidY = sideOverlook && Math.abs(start - length * 0.48) < 28;
        const size = (row ? 1.85 : nearMidY ? 1.32 : 0.96) + random() * (row ? 0.45 : 0.18);
        const front = (row ? cityLevels.galleryDepth + 0.85 : 0.36) + random() * 0.24;
        const maxScale = (dims: readonly [number, number, number]): number => {
          const byLen = (end - start) / dims[0];
          // Gallery row footprints must stay strictly within (0, cityLevels.galleryDepth] from the map edge.
          const byDepth = row ? Infinity : (cityLevels.galleryDepth - front - 0.12) / dims[1];
          return Math.min(size, byLen, byDepth);
        };
        let kind: BuildingKind=types[offset], best=-1;
        for (let j=0;j<types.length;j++) {
          const candidate=types[(offset+j)%types.length];
          const dims = envelopes[candidate], scale = maxScale(dims);
          if (scale < 0.45) continue;
          const [w,d] = dims;
          const [x,y]=edge(start+w*scale/2,front+d*scale/2);
          // Both streets and the return around a corner can appear together in the overview camera.
          let distance=1;
          for (const other of used.get(candidate) ?? []) {
            distance=Math.min(distance,((other.x-x)/46)**2+((other.y-y)/33)**2);
          }
          if (distance>best) {kind=candidate;best=distance;}
          if (best===1) break;
        }
        const dims=envelopes[kind], scale=maxScale(dims);
        const width = dims[0]*scale, depth = dims[1]*scale, height = dims[2]*scale;
        const [x,y] = edge(start+width/2,front+depth/2);
        const place={ x,y,kind,width,depth,height,bottom,yaw: baseRowYaw };
        places.push(place);
        reserve(place);
        start += width + (random()<0.13 ? 1.05 : 0.25);
      }
    }
  }
  // Outer skyline rows face inward across the retaining terraces (except south camera side, kept low/away).
  street(map.width,(along,offset) => [along,-offset],Math.PI,true,true,false);
  street(map.width,(along,offset) => [along,map.height+offset],0,true,false,false);
  street(map.height,(along,offset) => [-offset,along],-Math.PI/2,false,true,true);
  street(map.height,(along,offset) => [map.width+offset,along],Math.PI/2,false,true,true);
  return places;
}
