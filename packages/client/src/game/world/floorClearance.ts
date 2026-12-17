interface Point { x:number; y:number }
interface Bed extends Point { w:number; h:number }

/** Circular clearance also covers a drain or a rotated legend. */
export function clearOfBeds(point:Point, margin:number, beds:readonly Bed[]):boolean {
  return beds.every(b=>Math.hypot(Math.max(0,Math.abs(point.x-b.x)-b.w/2),
    Math.max(0,Math.abs(point.y-b.y)-b.h/2))>margin);
}
