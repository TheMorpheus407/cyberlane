// The scenes of `captureSudoFx.ts` with FX_MODE=play: what happens between abilities. Each scene records frames
// and the per-frame timeline of `playProbe.ts`:
//   arrive    the Uplink's arrival on the base pad: she has to stand in her idle afterwards
//   reentry   the re-entry after a death, the same question
//   walk_*    walking along District's bottom lane in six directions: nothing under her but shadow and ring
//   session   two minutes of ordinary play (`captureSudoSession.ts`), only when asked for by name
import { writeFileSync } from "node:fs";
import { join } from "node:path";
import type { Entity, MatchContext, World } from "@cyberlane/sim";
import { captureSession } from "./captureSudoSession.ts";
import { sleep } from "./cdp.ts";
import type { Tab } from "./cdp.ts";
import { clipRuns, pageNow, readPlayProbe, startPlayProbe } from "./playProbe.ts";
import type { ClipRun } from "./playProbe.ts";

export interface PlayStage {
  tab: Tab;
  /** Expression of the running game in the page. */
  game: string;
  out: string;
  spot: { x: number; y: number };
  /** +1 when the own team attacks toward +x. */
  fwd: number;
  reset(foeDx: number): Promise<void>;
  killSelf(): Promise<void>;
  pressUplink(): Promise<void>;
  rightClickGround(x: number, y: number): Promise<void>;
  burst(dir: string, prefix: string, offsetsMs: number[]): Promise<string[]>;
  key(code: string, key: string, keyCode: number): Promise<void>;
  /** Aims at a point on the ground, presses the Program's key and confirms with a click. */
  castAt(code: string, key: string, keyCode: number, x: number, y: number): Promise<void>;
  /** Runs on the server's match at the next tick boundary. */
  server<T>(what: string, fn: (m: { ctx: MatchContext; world: World }) => T): Promise<T>;
  self(m: { ctx: MatchContext; world: World }): Entity;
  foe(m: { ctx: MatchContext; world: World }): Entity;
  enemySeat: number;
}

const WALKS: readonly { name: string; dx: number; dy: number }[] = [
  { name: "forward", dx: 7, dy: 0 },
  { name: "back", dx: -7, dy: 0 },
  { name: "up", dx: 0, dy: -3.2 },
  { name: "down", dx: 0, dy: 3.2 },
  { name: "diagonal_up", dx: 6, dy: -2.6 },
  { name: "diagonal_down", dx: -6, dy: 2.6 },
];

interface SceneReport {
  runs: ClipRun[];
  /** Most effect lights alive in any frame of the scene. */
  lights: number;
}

async function report(s: PlayStage, markMs: number): Promise<SceneReport> {
  const rows = await readPlayProbe(s.tab, markMs);
  return { runs: clipRuns(rows, markMs), lights: rows.reduce((n, r) => Math.max(n, r.lights), 0) };
}

export async function capturePlayScenes(s: PlayStage, want: (scene: string) => boolean, onlySession: boolean): Promise<Record<string, SceneReport>> {
  const { tab, game: g, spot } = s;
  const reports: Record<string, SceneReport> = {};
  const followSelf = () => tab.eval(`(() => { const me = ${g}.latest.self; ${g}.debugCamera(me.x, me.y, 24, false); })()`);
  if (onlySession) {
    await captureSession(s);
    return reports;
  }
  await startPlayProbe(tab);

  if (want("arrive")) {
    await s.reset(16);
    // She walks first, as a player does before porting home: a move order is open when the channel starts.
    await s.rightClickGround(spot.x - s.fwd * 3, spot.y + 1.5);
    await sleep(500);
    await s.pressUplink();
    await tab.waitFor(`Math.hypot(${g}.latest.self.x - ${spot.x}, ${g}.latest.self.y - ${spot.y}) > 20`, "Uplink arrival", 9000);
    const mark = await pageNow(tab);
    await followSelf();
    await s.burst(join(s.out, "arrive"), "arrive", [30, 150, 300, 500, 800, 1200, 1800, 2600]);
    reports.arrive = await report(s, mark);
  }

  if (want("reentry")) {
    await s.reset(4.2);
    await s.rightClickGround(spot.x - s.fwd * 6, spot.y);
    await sleep(250);
    await s.killSelf();
    await tab.waitFor(`${g}.latest?.self.alive === false`, "death", 3000);
    await tab.eval(`document.querySelectorAll('.recap,.damage-recap').forEach(e => e.style.display = 'none')`);
    await tab.waitFor(`${g}.latest?.self.alive === true`, "re-entry", 9000);
    const mark = await pageNow(tab);
    await followSelf();
    await s.burst(join(s.out, "reentry"), "reentry", [30, 200, 500, 900, 1400, 2000, 2800]);
    reports.reentry = await report(s, mark);
  }

  for (const w of WALKS) {
    const scene = `walk_${w.name}`;
    if (!want("walk") && !want(scene)) continue;
    await s.reset(30);
    await tab.eval(`${g}.debugCamera(${spot.x + s.fwd * w.dx * 0.5}, ${spot.y + w.dy * 0.5}, 24, false)`);
    await sleep(700);
    const mark = await pageNow(tab);
    await s.rightClickGround(spot.x + s.fwd * w.dx, spot.y + w.dy);
    await s.burst(join(s.out, scene), scene, [150, 400, 650, 900, 1150, 1400, 1900]);
    reports[scene] = await report(s, mark);
  }

  writeFileSync(join(s.out, "play-timeline.json"), JSON.stringify(reports, null, 1));
  for (const [scene, r] of Object.entries(reports)) {
    console.log(`PLAY ${scene}: lights ${r.lights}; ` + r.runs.map((run) => `${run.clip} ${run.at}+${run.ms}ms top ${run.topSpeed.toFixed(1)}`).join(" | "));
  }
  return reports;
}
