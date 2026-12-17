import type { Run, StreetPlan } from "./streetPlan.ts";
import { printFrame } from "./printFrame.ts";
import { clearOfBeds } from "./floorClearance.ts";
import { sampleField, type Field } from "./fields.ts";

export const motifs = ["shoulder", "dash", "hazard", "chevron", "station", "exchange"] as const;
export const alphabet = "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789";
interface Point { x: number; y: number }
export interface RoadPrint extends Point {
  motif: typeof motifs[number]; width: number; depth: number; angle: number; opacity: number;
}
export interface Inscription extends Point { text: string; size: number; angle: number; opacity: number }
export const glyphAdvance = .68;
export const spaceAdvance = .44;

export function textWidth(text: string, size: number): number {
  let w = 0;
  for (const ch of text) w += size * (ch === " " ? spaceAdvance : glyphAdvance);
  return w;
}

/** A legible inscription needs pavement under both ends even when its lane curves. */
export function supportedPrint(p:Inscription,walk:Field):boolean {
  const c=Math.cos(p.angle), s=Math.sin(p.angle), total=textWidth(p.text,p.size);
  let cursor = -total / 2;
  for (let i=0;i<=p.text.length;i++) {
    for (const across of [-.5,.5]) {
      const edge=across*p.size;
      if (sampleField(walk,p.x+c*cursor-s*edge,p.y+s*cursor+c*edge)>-.10) return false;
    }
    if (i < p.text.length) cursor += p.size * (p.text[i] === " " ? spaceAdvance : glyphAdvance);
  }
  return true;
}

function position(run: Run, along: number, across: number): Point {
  const c = Math.cos(run.angle), s = Math.sin(run.angle);
  return { x: run.x + c * along - s * across, y: run.y + s * along + c * across };
}

export function enamelPlan(plan: StreetPlan, walk:Field) {
  const marks: RoadPrint[] = [], labels: Inscription[] = [];
  function stamp(motif: RoadPrint["motif"], at: Point, width: number, depth: number, angle: number, opacity: number) {
    marks.push({ motif, ...at, width, depth, angle, opacity });
  }
  function label(text: string, at: Point, size: number, angle = 0, opacity = .74) {
    const c = Math.cos(angle), s = Math.sin(angle);
    const frame = printFrame({a:c,b:s,c:-s,d:c,e:at.x,f:at.y},0,0);
    const inscription={ ...at,text,size,angle:Math.atan2(frame.b,frame.a),opacity };
    if (supportedPrint(inscription,walk)) labels.push(inscription);
  }
  const reserved = [...plan.sites.map(s => ({ ...s, clear:s.radius+1.55 })),
    ...plan.shops.map(s => ({ ...s, clear:3.1*s.sx })),
    ...plan.aprons.flatMap(a=>a.spawns.map(p=>({...p,clear:1.70})))];
  const open = (p: Point, margin: number) => clearOfBeds(p,margin,plan.cover)
    && reserved.every(r => Math.hypot(r.x-p.x,r.y-p.y) > r.clear+margin);
  for (const run of plan.lanes) {
    const lip = run.radius-.56;
    for (const side of [-1,1]) {
      // Only paint lane shoulder lines where a real curb wall borders the lane, never slicing into open base plazas.
      let segStart: number | null = null;
      const step = 0.5;
      for (let along = 0; along <= run.length + 1e-6; along += step) {
        const a = Math.min(along, run.length);
        const p = position(run, a, side * lip);
        const curbLimit = plan.height < 100 ? -0.85 : -1.35;
        const nearCurb = sampleField(walk, p.x, p.y) > curbLimit;
        if (nearCurb && segStart === null) segStart = a;
        if ((!nearCurb || along >= run.length) && segStart !== null) {
          const segEnd = nearCurb ? a : Math.max(segStart, a - step);
          const len = segEnd - segStart;
          if (len >= 1.0) stamp("shoulder", position(run, (segStart + segEnd) * 0.5, side * lip), len, .18, run.angle, .63);
          segStart = null;
        }
      }
    }
    for (let x=2-run.station%4;x<run.length-.60;x+=4) {
      if (x<.6) continue;
      const p=position(run,x,0);
      if (open(p,.65)) stamp("dash",p,1.15,.105,run.angle,.56);
    }
    for (let x=2-run.station%16;x<run.length-1.4;x+=16) {
      if (x<1) continue;
      const id=String(Math.floor((run.station+x)/16)+1).padStart(2,"0");
      const name=position(run,x+1.7,lip-1);
      if (open(name,2)) {
        label(id,position(run,x,lip-1),.9,run.angle);
        label(run.name+" TRANSIT",position(run,x+2.04,lip-1),.25,run.angle);
      }
      const turn=run.angle+(x+run.station<run.middle ? 0 : Math.PI);
      stamp("chevron",position(run,x,-lip*.54),.82,.52,turn,.42);
      stamp("hazard",position(run,x+.5,-lip+.34),.82,.26,run.angle,.58);
    }
  }
  for (const [i,run] of plan.services.entries()) {
    const at=position(run,run.length*.46,run.radius-1.12);
    if (run.length>9 && open(at,2)) label(run.name+" "+String(i+1).padStart(2,"0"),at,.33,run.angle,.59);
  }
  for (const site of plan.sites) {
    // Defense Nodes and Gates use the clean recessed pavement hexagon in nodeHalo.ts instead of the clashing gold octagon pad.
    const clearance = site.title === "WRECKER" ? 5.65 : site.team && site.title !== "FRAME PORT" ? Math.max(site.radius + 1.05, 3.18) : site.radius + .68;
    const sep = site.title === "FRAME PORT" ? " " : "  ";
    label(site.serial + sep + (site.title === "FRAME PORT" ? "CORE" : site.title), { x: site.x, y: site.y + clearance }, .35);
  }
  for (const shop of plan.shops) stamp("exchange",shop,4.65*shop.sx,4.26*shop.sx,0,.95);
  for (const apron of plan.aprons) {
    // Keep A/B FRAME PORT completely clear of CREDENCE, arrival dock rings, Core ring, and Hush's starting spot on both maps.
    const topDock = apron.spawns[0];
    const portPos = apron.depth < 16 && topDock
      ? { x: topDock.x, y: topDock.y - 2.25 }
      : { x: apron.team === "A" ? 14.2 : plan.width - 14.2, y: apron.framePort.y + 2.0 };
    label(apron.team + " FRAME PORT", portPos, .38);
    apron.spawns.forEach((p,i)=>label(String(i+1).padStart(2,"0"),p,.52));
  }
  return {marks,labels};
}
