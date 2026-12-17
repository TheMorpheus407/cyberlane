import { writeFileSync } from "node:fs";
import { join } from "node:path";
import type { Entity, MatchContext, World } from "@cyberlane/sim";
import { sleep, type Tab } from "./cdp.ts";
import type { SceneRecorder } from "./soundCapture.ts";

export interface FieldFixture {
  tab: Tab;
  recorder: SceneRecorder;
  outDir: string;
  stage<T>(label: string, fn: (m: { ctx: MatchContext; world: World }) => T): Promise<T>;
  put(e: Entity, x: number, y: number): void;
  stand(fn: ((m: { ctx: MatchContext; world: World }) => void) | null): void;
}
export const game = "window.__cyber.game()";

const stills = process.env.FIELD_STILLS === "1";
const cameraCenters = new WeakMap<Tab, [number, number]>();

export async function beginField(f: FieldFixture, id: string): Promise<void> {
  if (!stills) await f.recorder.begin(id);
}

export async function fieldStill(f: FieldFixture, id: string): Promise<void> {
  if (!stills) return;
  const capture = async (name: string) => {
    if (process.env.FIELD_PAIR === "1") {
      const positions = await f.tab.eval(`(() => {
        const g=${game}, d=g.debug(), o=g.objectivesDebug();
        const zones=(g.latest?.zones ?? []).map(z=>({...d.toScreen(z.x,z.y),kind:z.kind,team:z.team}));
        return {entities:d.entities.filter(e=>e.onScreen), pickups:o.pickups, sensors:o.sensors, zones};
      })()`);
      writeFileSync(join(f.outDir,name+"-positions.json"),JSON.stringify(positions));
    }
    const shot = await f.tab.send<{ data: string }>("Page.captureScreenshot", { format: "jpeg", quality: 94 });
    writeFileSync(join(f.outDir,name+".jpg"), Buffer.from(shot.data,"base64"));
  };
  if (process.env.FIELD_PAIR !== "1") return capture(id);
  const center = cameraCenters.get(f.tab);
  if (!center) throw Error("Missing field camera for " + id);
  for (const distance of [19, 33]) {
    await f.tab.eval(`${game}.debugCamera(${center[0]},${center[1]},${distance},true)`);
    await sleep(150);
    await capture(id.replace(/-(19|33)$/, "") + "-" + distance);
  }
}

export async function finishField(f: FieldFixture, id: string): Promise<void> {
  f.stand(null);
  if (stills) return;
  const result = await f.recorder.finish(id,id);
  if (result.frames < 2 || !result.loudness.samplePeak) throw Error("Missing frames or sound for " + id);
  writeFileSync(join(f.outDir,id+"-capture.json"),JSON.stringify(result,null,2));
}

export async function fieldCamera(tab: Tab, x: number, y: number, zoom: number): Promise<void> {
  cameraCenters.set(tab, [x,y]);
  await tab.eval(`${game}.debugCamera(${x},${y},${zoom})`);
  await tab.eval(`${game}.debugCamera(${x},${y},${zoom},true)`);
  await sleep(1050);
}
