import type { MapData } from "@cyberlane/protocol";
import type { BuildingPlace } from "./layout.ts";
import { StreetEdge, streetDistrict } from "./edges.ts";
import { objectiveLandmarkDimensions } from "./objectiveLandmarks.ts";
import { occupiedCells, sceneryGrid } from "../solidFootprints.ts";
import { isPocketKind } from "./dimensions.ts";
import {openBay} from "./catalog.ts";
import { buildingLights } from "./windowSockets.ts";
import { openDrop } from "../drawnGround.ts";

type SiteKind = "architecture" | "annex" | "fixture" | "blank" | "offDeck";
interface Category { metres: number; architecture: number; annex: number; fixture: number; litFront: number;
  blank: number; offDeck: number; longestBlank: number }

function rayEntry(x: number,y: number,dx: number,dy: number,v: BuildingPlace): number {
  const c = Math.cos(v.yaw), s = Math.sin(v.yaw), rx = x-v.x, ry = y-v.y;
  const axes = [[rx*c-ry*s,dx*c-dy*s,v.width/2],[rx*s+ry*c,dx*s+dy*c,v.depth/2]];
  let lo = 0, hi = Infinity;
  for (const [o,d,r] of axes) {
    if (Math.abs(d) < 1e-7) { if (Math.abs(o)>r) return Infinity; continue; }
    const a = (-r-o)/d, b = (r-o)/d;
    lo = Math.max(lo,Math.min(a,b)); hi = Math.min(hi,Math.max(a,b));
  }
  return lo <= hi ? lo : Infinity;
}

export function frontageSurvey(map: MapData, loops: number[][], places: BuildingPlace[]) {
  const grid = sceneryGrid(map);
  const open = openDrop(map);
  const empty = (): Category => ({ metres:0,architecture:0,annex:0,fixture:0,litFront:0,blank:0,offDeck:0,longestBlank:0 });
  const lights = new Map(places.map(p=>[p,buildingLights(p)] as const));
  const summary: Record<string,Category> = {};
  const contours = loops.map((vertices,i) => {
    const path = new StreetEdge(vertices);
    const count = Math.ceil(path.length);
    const step = path.length/count;
    const samples = [];
    let last = "", run = 0;
    for (let k=0;k<count;k++) {
      const f = path.frame((k+.5)*step,.75);
      const tag = streetDistrict(map,f.x,f.y);
      const group = summary[tag] ??= empty();
      group.metres += step;
      const x = f.x-1.7*f.nx, y = f.y-1.7*f.ny;
      // Narrow median points may have no buildable square behind them, and behind the balustrade of the opening over
      // the lower promenade or of the drops beside the bases there is no deck at all. The report exposes their length.
      let kind: SiteKind = "offDeck";
      if (x>.6 && x<map.width-.6 && y>.6 && y<map.height-.6 && !open(x,y) &&
          !occupiedCells(grid,{ x,y,yaw:f.yaw,width:1,depth:1 }).length) {
        kind = "blank";
      }
      let nearestLight = Infinity, main = Infinity, annex = Infinity, furnishing = Infinity;
      for (const p of places) {
        if ((p.x-f.x)**2+(p.y-f.y)**2 > (4.5 + (p.width+p.depth)/2)**2) continue;
        const distance = rayEntry(f.x,f.y,-f.nx,-f.ny,p);
        if (distance>4.5) continue;
        if (["vehicle","market-hauler","bench","planter","planter-hazel","planter-rain"].includes(p.kind) || openBay(p.kind) || Object.hasOwn(objectiveLandmarkDimensions,p.kind)) {
          furnishing = Math.min(furnishing,distance);
        } else if (isPocketKind(p.kind)) annex = Math.min(annex,distance);
        else main = Math.min(main,distance);
        if (lights.get(p)?.some(l=>l.nx*f.nx+l.nz*f.ny>.28 && Math.hypot(l.x-f.x,l.z-f.y)<6.5)) {
          nearestLight = Math.min(nearestLight,distance);
        }
      }
      // An instrument cabinet in front of a real row cannot count as the row itself.
      if (main<Infinity) kind="architecture";
      else if (annex<Infinity) kind="annex";
      else if (furnishing<Infinity) kind="fixture";
      if (nearestLight<=Math.min(main,annex,furnishing)+.15 && nearestLight<Infinity) group.litFront+=step;
      group[kind] += step;
      run = kind !== "blank" ? 0 : last===tag ? run+step : step;
      group.longestBlank = Math.max(group.longestBlank,run); last=tag;
      samples.push({ x:f.x,y:f.y,tag,kind });
    }
    const first = samples[0], final = samples.at(-1);
    if (first?.kind === "blank" && final?.kind === "blank" && first.tag === final.tag) {
      let head = 0, tail = 0;
      while (head < count && samples[head].tag===first.tag && samples[head].kind==="blank") head++;
      while (tail < count-head && samples[count-1-tail].tag===first.tag && samples[count-1-tail].kind==="blank") tail++;
      const group = summary[first.tag];
      group.longestBlank = Math.max(group.longestBlank,(head+tail)*step);
    }
    return { index:i,length:path.length,samples };
  });
  return { summary, contours };
}
