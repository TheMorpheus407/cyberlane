import type { Bounds, StreetVolume } from "../shopPlan.ts";
import { bayBounds } from "../shopPlan.ts";

interface Plot { bounds: Bounds; volume: StreetVolume }

/** A diagonal curb and a shopfront can share an axis-aligned bounding box without touching each other. */
function touches(a: StreetVolume,b: StreetVolume): boolean {
  const dx = a.x-b.x, dy = a.y-b.y;
  const cosA = Math.cos(a.yaw), sinA = Math.sin(a.yaw);
  const cosB = Math.cos(b.yaw), sinB = Math.sin(b.yaw);
  const c = Math.abs(cosA*cosB + sinA*sinB);
  const s = Math.abs(sinA*cosB - cosA*sinB);
  return Math.abs(dx*cosA-dy*sinA)*2 < a.width+b.width*c+b.depth*s &&
    Math.abs(dx*sinA+dy*cosA)*2 < a.depth+b.width*s+b.depth*c &&
    Math.abs(dx*cosB-dy*sinB)*2 < b.width+a.width*c+a.depth*s &&
    Math.abs(dx*sinB+dy*cosB)*2 < b.depth+a.width*s+a.depth*c;
}

export class Plots {
  private rows = new Map<number,Map<number,Plot[]>>();

  add(volume: StreetVolume): void {
    const bounds = bayBounds(volume), plot = { volume,bounds };
    for (let z=Math.floor(bounds.top/8); z<=Math.floor(bounds.bottom/8); z++) {
      let row = this.rows.get(z);
      if (!row) { row = new Map(); this.rows.set(z,row); }
      for (let x=Math.floor(bounds.left/8); x<=Math.floor(bounds.right/8); x++) {
        const bucket = row.get(x);
        if (bucket) bucket.push(plot);
        else row.set(x,[plot]);
      }
    }
  }

  available(volume: StreetVolume, bounds: Bounds): boolean {
    for (let z=Math.floor(bounds.top/8); z<=Math.floor(bounds.bottom/8); z++) {
      const row = this.rows.get(z);
      if (!row) continue;
      for (let x=Math.floor(bounds.left/8); x<=Math.floor(bounds.right/8); x++) {
        const bucket = row.get(x);
        if (bucket?.some(p => p.bounds.right > bounds.left && p.bounds.left < bounds.right &&
          p.bounds.bottom > bounds.top && p.bounds.top < bounds.bottom && touches(p.volume, volume))) return false;
      }
    }
    return true;
  }
}
