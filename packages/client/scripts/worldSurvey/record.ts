import { mkdirSync, writeFileSync } from "node:fs";
import { join } from "node:path";
import type { MapData } from "@cyberlane/protocol";
import { surveyRoutes, type SurveyRoute } from "./routes.ts";
import { surveyGrid } from "./grid.ts";
import { auditStops } from "./auditStops.ts";

interface Tab {
  send<T>(method: string, params: Record<string,unknown>): Promise<T>;
  eval<T>(expression: string): Promise<T>;
  size(w: number,h: number): Promise<void>;
  errors: string[];
}

export async function recordSurvey(map: MapData, tab: Tab, directory: string,
  move: (x: number,z: number,zoom: number) => Promise<{x:number; y:number}>): Promise<void> {
  const grid = process.env.LOOK_GRID === "1";
  // LOOK_STOPS=audit: one still per lane stretch, base and camp at the match camera's default zoom, as PNG.
  const audit = process.env.LOOK_STOPS === "audit";
  // LOOK_POSES="name:x,z;x,z": stills of these camera points in the same way (a camera a player sent a picture of),
  // LOOK_SIZE=3428x1624 for a frame other than 1920 x 1080.
  const posed: SurveyRoute[] | null = process.env.LOOK_POSES ? process.env.LOOK_POSES.split("|").map(route => {
    const [name,points] = route.split(":");
    return { name, poses: points.split(";").map(p => p.split(",").map(Number) as [number,number]) };
  }) : null;
  const stills = audit || posed !== null;
  const [width,height] = (process.env.LOOK_SIZE ?? "1920x1080").split("x").map(Number);
  const routes = posed ?? (audit ? auditStops(map) : grid ? surveyGrid(map) : surveyRoutes(map));
  const first = Number(process.env.LOOK_FIRST ?? 0), count = Number(process.env.LOOK_COUNT ?? routes.length);
  const zooms = process.env.LOOK_ZOOM ? [Number(process.env.LOOK_ZOOM)] : stills ? [24] : [19,33];
  if (zooms.some(z => z !== 19 && z !== 33 && z !== 24) || !routes[first] || !Number.isInteger(count) || count < 1) {
    throw new Error("Invalid survey range");
  }
  mkdirSync(directory,{ recursive: true });
  const measured: object[] = [];
  writeFileSync(join(directory,"routes.json"),JSON.stringify(routes));
  // LOOK_PLAIN=1 records the same routes without the material layer and the shadow pass (comparison boards).
  if (process.env.LOOK_PLAIN === "1") await tab.eval("(() => { const game = window.__cyber.game(); game.debugMaterials(false); game.debugShadows(false); })()");
  await tab.size(width,height);
  await tab.eval("document.querySelectorAll('canvas').forEach(c => { if (!c.closest('.hud')) c.style.zIndex = '9999'; })");
  for (const route of routes.slice(first,first+count)) for (const zoom of zooms) {
    const folder = join(directory,route.name+"-"+zoom);
    mkdirSync(folder,{ recursive: true });
    for (const [index,[x,z]] of route.poses.entries()) {
      const at = await move(x,z,zoom);
      // An audit stop waits for the high detail of the buildings in view to stream in.
      if (index === 0 || grid || stills) await new Promise(resolve => setTimeout(resolve,stills ? 2600 : grid ? 220 : 620));
      const status = await tab.eval<string>(`(async () => {
        const game = window.__cyber.game();
        for (let i=0;i<75;i++) {
          await new Promise(requestAnimationFrame);
          const d=game.debug(), s=d.server;
          if (!s?.alive) return "operative down";
          if (Math.hypot(s.x-${at.x},s.y-${at.y})>2.2) continue;
          const centre=d.toScreen(${x},${z});
          if (Math.abs(centre.x-${width/2})>2 || Math.abs(centre.y-${height/2})>2) {
            game.debugCamera(${x},${z},${zoom});
            continue;
          }
          if (${grid || posed !== null}) return "ready";
          const actor=game.assetDebug().figures.find(f=>f.seat===game.match.seat);
          if (actor?.figure==="hush" && actor.onScreen && !actor.placeholder &&
              actor.sx>65 && actor.sx<${width-65} && actor.sy>45 && actor.sy<${height-45}) return "ready";
        }
        return "operative missed position or camera";
      })()`);
      if (status !== "ready") throw new Error(route.name+"/"+index+": "+status);
      const result = await tab.send<{data: string}>("Page.captureScreenshot",
        stills ? { format: "png" } : { format: "jpeg", quality: 89, optimizeForSpeed: true });
      writeFileSync(join(folder,String(index).padStart(4,"0")+(stills ? ".png" : ".jpg")),Buffer.from(result.data,"base64"));
      // What the frame costs at this camera: frames per second over three seconds, and what the renderer drew in
      // all its passes (the picture, the shadow pass, the road's mirror).
      if (posed) measured.push({ route: route.name, index, x, z, ...await tab.eval<object>(`(async () => {
        let frames=0; const start=performance.now();
        while (performance.now()-start<3000) { await new Promise(requestAnimationFrame); frames++; }
        const fps=Math.round(frames*1000/(performance.now()-start));
        // What the picture's instanced draws cost, by part and triangles per instance (the frame's largest ten):
        // which pieces the triangles go to.
        const cost={};
        window.__cyber.game().scene.traverseVisible(o=>{
          if (!o.isInstancedMesh || !(o.layers.mask & 1)) return;
          const each=(o.geometry.index?.count ?? o.geometry.attributes.position.count)/3;
          const key=(o.name || "unnamed")+" x"+Math.round(each);
          cost[key]=(cost[key] ?? 0)+each*o.count;
        });
        const parts=Object.fromEntries(Object.entries(cost).sort((a,b)=>b[1]-a[1]).slice(0,10).map(([k,v])=>[k,Math.round(v)]));
        const w=window.__cyber.game().worldDebug();
        return { fps, drawn: w.render, parts, kit: w.kit };
      })()`) });
    }
    if (tab.errors.length) throw Error(tab.errors.join("\n"));
    writeFileSync(join(folder,"finished"),String(route.poses.length));
    console.log(`  ${map.id} ${route.name} ${zoom} m: ${route.poses.length} checked frames`);
  }
  if (posed) writeFileSync(join(directory,"frames.json"),JSON.stringify(measured,null,1));
  const timings = await tab.eval(`performance.getEntriesByType("resource")
    .filter(r=>new URL(r.name).origin===location.origin)
    .map(r=>({file:new URL(r.name).pathname,body:r.encodedBodySize,wire:r.transferSize}))`);
  writeFileSync(join(directory,`network-${zooms.join("-")}-${first}.json`),JSON.stringify(timings));
}
