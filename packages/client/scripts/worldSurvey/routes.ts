import type { MapData } from "@cyberlane/protocol";

type Point = readonly [number,number];
export interface SurveyRoute { name: string; poses: Point[] }

function sample(vertices: Point[]): Point[] {
  const points: Point[] = [];
  for (let i = 1; i < vertices.length; i++) {
    const [ax,az] = vertices[i-1], [bx,bz] = vertices[i];
    const count = Math.max(1, Math.ceil(Math.hypot(bx-ax,bz-az)/1.05));
    for (let n = 0; n < count; n++) {
      points.push([Number((ax+(bx-ax)*n/count).toFixed(3)),Number((az+(bz-az)*n/count).toFixed(3))]);
    }
  }
  return [...points,vertices[vertices.length-1]];
}

export function surveyRoutes(map: MapData): SurveyRoute[] {
  const routes: SurveyRoute[] = [];
  const add = (name: string, vertices: Point[]) => routes.push({ name, poses: sample(vertices) });
  const orbit = (name: string, x: number, z: number, r: number) => add(name,
    Array.from({ length: 13 }, (_,i) => [x+r*Math.cos(i*Math.PI/6),z+0.8*r*Math.sin(i*Math.PI/6)]));
  for (const lane of map.lanes) add("lane-"+lane.id,lane.waypoints.map(p => [p.x,p.y]));
  for (const b of map.bases) orbit("bases-"+b.team,b.x,b.y,9);
  for (const c of map.camps) orbit("camps-"+c.id,c.x,c.y,4.8);
  for (const o of map.objectives) orbit("objectives-"+o.id,o.x,o.y,3.2);
  map.walkable.forEach((s,i) => {
    if (s.shape === "capsule" && s.tag !== "lane") {
      add(s.tag+"-"+String(i).padStart(2,"0"),[[s.ax,s.ay],[s.bx,s.by]]);
    }
  });
  return routes;
}
