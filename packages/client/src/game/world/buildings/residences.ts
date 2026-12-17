import type { BuildingPlace } from "./layout.ts";

export const residentialEnvelopes = {
  "courtyard-west":[5.1,4.49,6.48],
  "trades-house":[5.1,5.05,6.67],
  "laundry-roof":[4.8,4.17,5.83],
  "brass-walkup":[4.5,4.21,7.86],
} as const;

const rooflines=["tenement","courtyard",...Object.keys(residentialEnvelopes) as (keyof typeof residentialEnvelopes)[]] as const;

/** Keep a block's first residential landmark, then select a different roofline on nearby surveyed lots. */
type House = typeof rooflines[number];
type Envelopes = Record<House,readonly [number, number, number]>;

export function residentialLots(places: BuildingPlace[], envelopes: Envelopes): void {
  const neighbours=new Map<string,BuildingPlace[]>();
  for (const place of places) {
    if (place.kind!=="tenement" && place.kind!=="courtyard") continue;
    function distance(kind:string):number {
      let nearest=Infinity;
      for (const other of neighbours.get(kind) ?? []) {
        nearest=Math.min(nearest,((other.x-place.x)/33)**2+((other.y-place.y)/22)**2);
      }
      return nearest;
    }
    let best=distance(place.kind);
    if (best<1) {
      const offset=Math.abs(Math.round(place.x*5+place.y*3))%rooflines.length;
      for (let i=0;i<rooflines.length;i++) {
        const kind=rooflines[(i+offset)%rooflines.length];
        const next=distance(kind);
        if (next>best) {place.kind=kind;best=next;}
      }
    }
    // The reservation may have housed a wider, lower building. Its replacement must keep its own proportions.
    const [width, depth, height] = envelopes[place.kind];
    const scale = Math.min(place.width/width, place.depth/depth, place.height/height);
    place.width = width*scale;
    place.depth = depth*scale;
    place.height = height*scale;
    const row=neighbours.get(place.kind);
    if (row) row.push(place);
    else neighbours.set(place.kind,[place]);
  }
}
