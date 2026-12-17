import type { MapData } from "@cyberlane/protocol";
import type { SurveyRoute } from "./routes.ts";

/** The camera covers about 30 x 20 m at the default zoom: stops this far apart along a lane leave no stretch unseen. */
const LANE_STEP = 18;

/** One still per stop at the match camera (the environment audit's sheets): along every lane, around both bases, every camp. */
export function auditStops(map: MapData): SurveyRoute[] {
  const routes: SurveyRoute[] = [];
  for (const lane of map.lanes) {
    const poses: [number, number][] = [];
    for (let i = 1; i < lane.waypoints.length; i++) {
      const a = lane.waypoints[i - 1], b = lane.waypoints[i];
      const count = Math.max(1, Math.round(Math.hypot(b.x - a.x, b.y - a.y) / LANE_STEP));
      for (let n = 0; n < count; n++) poses.push([a.x + ((b.x - a.x) * n) / count, a.y + ((b.y - a.y) * n) / count]);
    }
    const last = lane.waypoints[lane.waypoints.length - 1];
    poses.push([last.x, last.y]);
    routes.push({ name: "lane-" + lane.id, poses });
  }
  for (const b of map.bases) {
    const rim = b.r * 0.75;
    routes.push({ name: "base-" + b.team, poses: [[b.x, b.y], ...Array.from({ length: 6 }, (_, k): [number, number] =>
      [b.x + rim * Math.sin((k * Math.PI) / 3), b.y - rim * Math.cos((k * Math.PI) / 3)])] });
  }
  if (map.camps.length) routes.push({ name: "camps", poses: map.camps.map((c): [number, number] => [c.x, c.y]) });
  if (map.objectives.length) routes.push({ name: "objectives", poses: map.objectives.map((o): [number, number] => [o.x, o.y]) });
  return routes;
}
