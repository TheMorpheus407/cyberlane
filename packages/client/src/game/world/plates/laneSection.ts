import type { MapData } from "@cyberlane/protocol";

export function laneSection(lane: MapData["lanes"][number], x: number): { z: number; yaw: number } | null {
  for (let i = 1; i < lane.waypoints.length; i++) {
    const a = lane.waypoints[i - 1], b = lane.waypoints[i];
    const dx = b.x - a.x;
    if (dx === 0 || x < Math.min(a.x, b.x) || x > Math.max(a.x, b.x)) continue;
    return { z: a.y + (b.y - a.y) * (x - a.x) / dx, yaw: -Math.atan2(b.y - a.y, dx) };
  }
  return null;
}
