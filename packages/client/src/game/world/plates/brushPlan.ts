import type { Grid, MapData } from "@cyberlane/sim";
import type { WorldQuality } from "../../render/quality.ts";
import { seededRandom } from "../random.ts";

export type BrushGrid = Pick<Grid,"cell" | "cols" | "rows" | "cover">;
export type Plant = "iris" | "fern" | "rush";
export interface Crown {
  x: number; z: number; species: Plant; radius: number; height: number; heading: number; seed: number;
}
const individuals = {
  fern: ["fern-spread", "fern-upright"],
  iris: ["iris-fan", "iris-arch"],
  rush: ["rush-fan", "rush-tuft"],
} as const;

export function specimen(crown: Crown): string { return individuals[crown.species][crown.seed % 2]; }

export interface Bed {
  id: number; left: number; right: number; top: number; bottom: number; crowns: Crown[];
}

export function brushCell(grid: BrushGrid, x: number, z: number): number {
  const col = Math.floor(x/grid.cell), row = Math.floor(z/grid.cell);
  return col >= 0 && col < grid.cols && row >= 0 && row < grid.rows ? grid.cover[row*grid.cols+col] : -1;
}

/** Bit 0 is the exact cover mask. The other bits mark soil edges facing bare paving. */
export function soilEdges(grid:BrushGrid):Uint8Array {
  return Uint8Array.from(grid.cover,(id,i) => {
    if (id<0) return 0;
    const column=i%grid.cols,row=Math.floor(i/grid.cols);
    return 1
      | (column===0 || grid.cover[i-1]<0 ? 2 : 0)
      | (column+1===grid.cols || grid.cover[i+1]<0 ? 4 : 0)
      | (row===0 || grid.cover[i-grid.cols]<0 ? 8 : 0)
      | (row+1===grid.rows || grid.cover[i+grid.cols]<0 ? 16 : 0);
  });
}

function plantingClearance(grid: BrushGrid,id: number,x: number,z: number,radius: number): number {
  const cell = grid.cell;
  let distance = radius;
  for (let row=Math.floor((z-radius)/cell); row<=Math.floor((z+radius)/cell); row++) {
    for (let col=Math.floor((x-radius)/cell); col<=Math.floor((x+radius)/cell); col++) {
      if (brushCell(grid,(col+.5)*cell,(row+.5)*cell) === id) continue;
      const dx = Math.max(col*cell-x,0,x-(col+1)*cell);
      const dz = Math.max(row*cell-z,0,z-(row+1)*cell);
      distance = Math.min(distance,Math.hypot(dx,dz));
    }
  }
  return distance;
}

/** A colony follows its neighbours, giving the reed line and sprawling ferns different silhouettes within one bed. */
export function brushBeds(map: MapData, grid: BrushGrid & Pick<Grid,"nav">, quality: WorldQuality): Bed[] {
  const beds: Bed[] = [];
  for (const rect of map.cover) {
    const random = seededRandom((rect.id+73)*49781+map.width*337);
    const left = Math.floor((rect.x-rect.w/2)/grid.cell)*grid.cell;
    const right = Math.ceil((rect.x+rect.w/2)/grid.cell)*grid.cell;
    const top = Math.floor((rect.y-rect.h/2)/grid.cell)*grid.cell;
    const bottom = Math.ceil((rect.y+rect.h/2)/grid.cell)*grid.cell;
    const counts = quality === "low" ? 1.3 : quality === "medium" ? 1.85 : 2.6;
    const count = Math.round(rect.w*rect.h*counts);
    const crowns: Crown[] = [];
    const islands = Array.from({length:5},(_,i) => ({
      x:left + random()*(right-left), z:top + random()*(bottom-top),
      kind:(["iris","rush","fern"] as const)[(rect.id+i)%3],
    }));
    for (let attempt=0; attempt<count*5 && crowns.length<count; attempt++) {
      const x = left+random()*(right-left), z = top+random()*(bottom-top);
      if (brushCell(grid,x,z)!==rect.id) continue;
      const room = quality === "high" ? .32 : .42;
      if (crowns.some(c => (c.x-x)**2 + (c.z-z)**2 < room*room)) continue;
      const near = islands.reduce((best,p) => (p.x-x)**2 + (p.z-z)**2 < (best.x-x)**2 + (best.z-z)**2 ? p : best);
      const species = random()<.82 ? near.kind : islands[Math.floor(random()*islands.length)].kind;
      // Smaller crowns at the soil lip let the perimeter read between the overhanging leaves.
      const edging = Math.min(x-left,right-x,z-top,bottom-z) < .42;
      const size = (.75+.48*random()) * (edging ? .71 : 1);
      const desired = size*(species==="fern" ? .57 : species==="iris" ? .40 : .27);
      const radius = plantingClearance(grid,rect.id,x,z,desired+.03)-.03;
      if (radius < desired*.72) continue;
      crowns.push({ x,z,species,radius,
        height:size*(species==="fern" ? .51 : species==="iris" ? .64 : .86),
        heading:random()*2*Math.PI, seed:Math.floor(random()*0xffffffff) });
    }
    // A cover rectangle can meet a curved wall in just one open cell. Keep a small transplant
    // and the continuous soil receiver even when none of the full-size crowns fit that sliver.
    if (!crowns.length) {
      for (let z=top+grid.cell/2; z<bottom; z+=grid.cell) {
        for (let x=left+grid.cell/2; x<right; x+=grid.cell) {
          if (brushCell(grid,x,z)!==rect.id) continue;
          crowns.push({x,z,species:random()<.45 ? "rush" : "iris",radius:Math.min(grid.cell*.42,.26),height:.38,
            heading:random()*2*Math.PI,seed:Math.floor(random()*0xffffffff)});
        }
      }
    }
    // Slender beds can reject all the spreading ferns. A cluster of narrow sedges still fits their footprints.
    if (crowns.length>12 && crowns.every(c=>c.species===crowns[0].species)) {
      const meadow = crowns[0].species==="rush" ? "iris" : "rush";
      const nearest = [...crowns].sort((a,b)=>Math.hypot(a.x-left,a.z-top)-Math.hypot(b.x-left,b.z-top));
      for (const crown of nearest.slice(0,Math.ceil(crowns.length*.2))) crown.species=meadow;
    }
    // The core includes a strip of open cover inside its movement clearance along walls.
    // A low transplant clears the coping there without changing the footprint of the soil.
    for (const crown of crowns) {
      const cell = Math.floor(crown.z/grid.cell)*grid.cols+Math.floor(crown.x/grid.cell);
      if (grid.nav[cell]) continue;
      crown.height = Math.min(crown.height,.12);
      crown.radius = Math.min(crown.radius,.19);
    }
    if (crowns.length) beds.push({id:rect.id,left,right,top,bottom,crowns});
  }
  return beds;
}
