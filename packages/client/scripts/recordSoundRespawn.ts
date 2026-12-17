import { join } from "node:path";
import { sleep, type Tab } from "./cdp.ts";

interface RespawnActions {
  prepare(): Promise<void>;
  kill(): Promise<void>;
  pan(): Promise<void>;
}

export async function recordRespawn(tab: Tab, outDir: string, actions: RespawnActions) {
  const game = "window.__cyber.game()";
  const audio = "window.__cyber.audio";
  const takeState = () => tab.eval<{
    tick: number; soundTime: number; x: number; y: number; focusX: number; focusY: number;
    cameraLocked: boolean; announcerSpeaking: boolean; music: string | null; plays: number;
  }>(`(() => {
    const game = ${game};
    const { tick, self } = game.latest;
    const { focusX, focusY } = game.rig;
    const audio = ${audio};
    const report = audio.report();
    return { tick, soundTime: audio.currentTime, x: self.x, y: self.y, focusX, focusY, cameraLocked: game.locked,
      announcerSpeaking: audio.annSrc !== null, music: report.music, plays: report.played.op_respawn ?? 0 };
  })()`);
  await tab.waitFor(`${game}.latest.self.alive`, "own Operative is active before staging");
  const start = await takeState();
  await actions.prepare();
  await sleep(800);
  await actions.kill();
  await tab.waitFor(`!${game}.latest.self.alive`, "own Operative is offline");
  await actions.pan();
  const offline = await takeState();
  await tab.screenshot(join(outDir, "05-own-operative-offline.png"));
  await tab.waitFor(`${game}.latest.self.respawnIn <= ${game}.match.tickRate * 0.7`, "respawn is imminent");
  // A full announcer line during re-entry makes masking measurable in the captured mix.
  await tab.eval(`${audio}.announce("core_exposed_own")`);
  await tab.waitFor(`${game}.latest.self.alive`, "own Operative respawns");
  const respawn = await takeState();
  await tab.screenshot(join(outDir, "05-own-operative-respawn.png"));
  await actions.pan();
  const afterPan = await takeState();
  await sleep(950);
  const end = await takeState();
  return { start, offline, respawn, afterPan, end };
}
