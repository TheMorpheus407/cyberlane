import { bayBounds, type StreetVolume } from "../shopPlan.ts";
import { cityLevels } from "./lowerCity.ts";
import { overDrop } from "../drawnGround.ts";
import { overlookNorth, type Overlook } from "../overlook.ts";

export interface BankSite {
  x: number; y: number; yaw: number; bottom: number;
  width: number; depth: number; height: number;
}

/**
 * Close the full drop at both road levels, inside the setback to the first row of shops. Where the upper city is
 * open over the lower promenade (`overlook`), the drop from the deck runs around that opening instead of along the
 * map's south edge.
 */
export function quaySites(width: number, height: number, overlook: Overlook | null = null): BankSite[] {
  const sites: BankSite[] = [];
  const { deck, gallery, galleryDepth, street } = cityLevels;
  for (const [offset, top, bottom, depth] of [[0,deck,gallery,.28],[galleryDepth,gallery,street,.65]]) {
    const run = (length: number, yaw: number, at: (along: number) => [number,number], open: (x: number) => boolean = () => false): void => {
      const count = Math.max(1, Math.round(length/4));
      const pitch = length/count;
      for (let i=0; i<count; i++) {
        const [x,y] = at((i+.5)*pitch);
        if (open(x)) continue;
        // A few centimetres of overlap close the slight bevel on the ends of the castings.
        sites.push({x,y,yaw,depth,bottom: bottom-.045,width: pitch+.056,height: top-bottom+.045});
      }
    };
    const front = offset+depth/2;
    const opening = overlook && top === deck ? overlook : null;
    run(width+2*offset, Math.PI, t => [t-offset,-front]);
    run(width+2*offset, 0, t => [t-offset,height+front], x => opening !== null && x > opening.west && x < opening.east);
    run(height+2*(offset+depth), -Math.PI/2, t => [-front,t-offset-depth]);
    run(height+2*(offset+depth), Math.PI/2, t => [width+front,t-offset-depth]);
    if (opening) {
      const o = opening;
      const lean = Math.atan(o.slope);
      // The wall under the balustrade, in two straight runs that meet under the lane's southernmost point.
      for (const [from, to, yaw] of [[o.west, o.apexX, -lean], [o.apexX, o.east, lean]] as const) {
        run(Math.hypot(to-from, (to-from)*o.slope), yaw, t => {
          const x = from + t*Math.cos(lean);
          return [x, overlookNorth(o, x) - depth/2];
        });
      }
      // Its two ends, from the balustrade to the map's edge.
      for (const [x, yaw] of [[o.west - depth/2, Math.PI/2], [o.east + depth/2, -Math.PI/2]] as const) {
        const north = overlookNorth(o, x < o.apexX ? o.west : o.east);
        run(height + depth - north, yaw, t => [x, north + t]);
      }
    }
  }
  return sites;
}

/** `open`: where the deck is cut away inside the map (the drops beside the bases); what stands there needs a foundation too. */
export function foundationSites(places: readonly (StreetVolume & { bottom: number })[], width: number, height: number,
  open: (x: number, y: number) => boolean = () => false): BankSite[] {
  const sites: BankSite[] = [];
  for (const p of places) {
    if (p.bottom < 0) continue;
    const b = bayBounds(p);
    if (b.left >= 0 && b.top >= 0 && b.right <= width && b.bottom <= height && !overDrop(open, p)) continue;
    const bottom = cityLevels.street;
    const courses = Math.max(1, Math.round((p.bottom-bottom)/4));
    const step = (p.bottom-bottom)/courses;
    for (let i=0; i<courses; i++) {
      sites.push({x:p.x,y:p.y,yaw:p.yaw,width:p.width,depth:p.depth,bottom:bottom+i*step-.035,height:step+.035});
    }
  }
  return sites;
}
