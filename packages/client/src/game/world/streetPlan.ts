import type { MapData } from "@cyberlane/sim";
import type { Placement } from "../worldPlan.ts";
import { serviceCourt } from "./yardSurfacePlan.ts";
import { portLabel } from "./framePort.ts";

type Team = MapData["bases"][number]["team"];
export interface Run {
  x: number; y: number; angle: number; length: number; radius: number; name: string;
}
export interface LaneRun extends Run {
  station: number; middle: number; startTeam: Team;
}
export interface Site {
  x: number; y: number; radius: number; title: string; serial: string; team?: Team;
}
export interface Apron {
  x: number; y: number; width: number; depth: number; team: Team;
  framePort: { x: number; y: number };
  spawns: { x: number; y: number }[];
}
export interface StreetPlan {
  width: number; height: number;
  cover: MapData["cover"];
  lanes: LaneRun[];
  services: Run[];
  sites: Site[];
  shops: Pick<Placement, "x" | "y" | "sx">[];
  aprons: Apron[];
}

export function streetPlan(map: MapData, placements: Placement[]): StreetPlan {
  const lanes: LaneRun[] = [];
  for (const lane of map.lanes) {
    const points = lane.waypoints;
    const start = points[0];
    if (!start) continue;
    const nearest = map.bases.reduce((a, b) =>
      Math.hypot(b.x - start.x, b.y - start.y) < Math.hypot(a.x - start.x, a.y - start.y) ? b : a);
    const runs: LaneRun[] = [];
    let station = 0;
    for (let i = 1; i < points.length; i++) {
      const a = points[i - 1], b = points[i];
      const shape = map.walkable.find(s => s.shape === "capsule" && s.tag === "lane" &&
        ((s.ax === a.x && s.ay === a.y && s.bx === b.x && s.by === b.y) ||
         (s.bx === a.x && s.by === a.y && s.ax === b.x && s.ay === b.y)));
      const length = Math.hypot(b.x - a.x, b.y - a.y);
      if (shape && length > 0) runs.push({
        x: a.x, y: a.y, angle: Math.atan2(b.y - a.y, b.x - a.x), length, radius: shape.r,
        station, middle: 0, name: lane.id.toUpperCase(), startTeam: nearest.team,
      });
      station += length;
    }
    for (const run of runs) lanes.push({ ...run, middle: station / 2 });
  }
  const services: Run[] = [];
  for (const s of map.walkable) {
    if (s.shape !== "capsule" || s.tag === "lane") continue;
    services.push({ x: s.ax, y: s.ay, angle: Math.atan2(s.by - s.ay, s.bx - s.ax),
      length: Math.hypot(s.bx - s.ax, s.by - s.ay), radius: s.r, name: s.tag === "trench" ? "DRAIN" : "SERVICE" });
  }
  const sites: Site[] = map.structures.map(s => ({
    x: s.x, y: s.y, radius: s.kind === "core" ? 5.17 : s.kind === "gate" ? 2.48 : 2.12,
    title: s.kind === "core" ? "FRAME PORT" : s.kind === "gate" ? "GATE" : "DEFENSE NODE",
    serial: s.kind === "core" ? map.name.toUpperCase() : "HOLDFAST", team: s.team,
  }));
  map.camps.forEach((c, i) => sites.push({ x: c.x, y: c.y, radius: 3.35,
    title: serviceCourt(c)?.title ?? "DEPOT", serial: String(i + 1).padStart(2, "0") }));
  map.objectives.forEach(o => sites.push({ x: o.x, y: o.y, radius: 4.1,
    title: o.type.toUpperCase(), serial: o.type === "relay" ? "LONGWAVE" : "GRUNDMANN" }));
  const shops = placements.filter(p => p.part === "shop_mark");
  const aprons = map.bases.filter(b => b.spawns.length > 0).map(b => {
    const xs = b.spawns.map(p => p.x), ys = b.spawns.map(p => p.y);
    const x = Math.min(...xs) - 2.2, y = Math.min(...ys) - 1.6;
    const apron = { x, y, width: Math.max(...xs) + 2.2 - x, depth: Math.max(...ys) + 1.6 - y };
    return { ...apron, team: b.team, spawns: b.spawns, framePort: portLabel(apron, b.spawns, shops) };
  });
  return { width: map.width, height: map.height, cover: map.cover, lanes, services, sites, aprons, shops };
}

/** Stationing along each lane keeps both approaches equal even on a curved street. */
export function approachAt(run: LaneRun, along: number): Team {
  return run.station + along < run.middle ? run.startTeam : run.startTeam === "A" ? "B" : "A";
}

export function laneEdgeAt(lanes: LaneRun[], x: number, y: number): Team | undefined {
  let closest = 0.8;
  let team: Team | undefined;
  for (const run of lanes) {
    const dx = x - run.x, dy = y - run.y;
    const c = Math.cos(run.angle), s = Math.sin(run.angle);
    const along = Math.max(0, Math.min(run.length, dx * c + dy * s));
    const gap = Math.abs(Math.hypot(dx - along * c, dy - along * s) - run.radius);
    if (gap < closest) {
      closest = gap;
      team = approachAt(run, along);
    }
  }
  return team;
}
