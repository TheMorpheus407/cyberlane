import type { Bed } from "./brushPlan.ts";

export function canopyCells(beds: readonly Bed[],width: number,height: number): Uint32Array {
  const cells=new Set<number>();
  for (const b of beds) {
    for (let z=Math.max(0,Math.floor(b.top)-2); z<Math.min(height,Math.ceil(b.bottom)+2); z++) {
      for (let x=Math.max(0,Math.floor(b.left)-2); x<Math.min(width,Math.ceil(b.right)+2); x++) cells.add(z*width+x);
    }
  }
  return Uint32Array.from(cells);
}

/** After tab resumption, cap the first step so even an instantaneous source change takes several visible frames. */
export function exposeLeaves(pixels:Uint8Array,target:Uint8Array,cells:Uint32Array,elapsed:number):boolean {
  const blend=elapsed<0 ? 1 : 1-Math.exp(-Math.min(70,elapsed)/280);
  let changed=false;
  for (const i of cells) {
    const difference=target[i]-pixels[i];
    if (!difference) continue;
    pixels[i]+=Math.sign(difference)*Math.ceil(Math.abs(difference)*blend);
    changed=true;
  }
  return changed;
}
