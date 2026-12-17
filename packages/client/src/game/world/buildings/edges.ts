import type { MapData } from "@cyberlane/protocol";
import { shapeDistance } from "../fields.ts";

export class StreetEdge {
  readonly length: number;
  private readonly ends: number[] = [0];
  private readonly vertices: number[];
  constructor(vertices: number[]) {
    this.vertices = vertices;
    let length = 0;
    for (let i = 0; i < vertices.length; i += 2) {
      const j = (i+2) % vertices.length;
      length += Math.hypot(vertices[j]-vertices[i],vertices[j+1]-vertices[i+1]);
      this.ends.push(length);
    }
    this.length = length;
  }

  at(metres: number) {
    const d = ((metres % this.length) + this.length) % this.length;
    let low = 0, high = this.ends.length - 1;
    while (low + 1 < high) {
      const mid = (low+high) >>> 1;
      if (this.ends[mid] <= d) low = mid;
      else high = mid;
    }
    const i = low*2, j = (i+2)%this.vertices.length;
    const t = (d-this.ends[low]) / (this.ends[high]-this.ends[low]);
    return { x: this.vertices[i]*(1-t)+this.vertices[j]*t, y: this.vertices[i+1]*(1-t)+this.vertices[j+1]*t };
  }

  frame(metres: number, width: number) {
    const a = this.at(metres-width/2), b = this.at(metres+width/2), centre = this.at(metres);
    const dx = b.x-a.x, dy = b.y-a.y;
    // A chord gives curved rows a common building line without kinking a single facade.
    const yaw = Math.atan2(-dy,dx);
    return { ...centre,yaw,nx: Math.sin(yaw),ny: Math.cos(yaw) };
  }
}

export function streetDistrict(map: MapData, x: number, y: number) {
  let nearest = map.walkable[0], minimum = Infinity;
  for (const s of map.walkable) {
    const distance = Math.abs(shapeDistance(s,x,y));
    if (distance < minimum) { nearest = s; minimum = distance; }
  }
  return nearest.tag;
}
