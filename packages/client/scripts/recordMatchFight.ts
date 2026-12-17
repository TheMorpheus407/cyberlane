import { createBot } from "@cyberlane/botclient";
import type { MatchStart, PlayerView } from "@cyberlane/protocol";
import { writeFileSync } from "node:fs";
import { join } from "node:path";
import { sleep, type Tab } from "./cdp.ts";
import type { SceneRecorder } from "./soundCapture.ts";
import { beginContactAudit, endContactAudit } from "./recordFeelAudit.ts";

// This eighth seat uses regular network commands and its filtered player view.
export async function recordMatchFight(tab: Tab, recorder: SceneRecorder, outDir: string, scene = "live"): Promise<void> {
  const game = "window.__cyber.game()";
  const match = await tab.eval<MatchStart>(game + ".match");
  const build = "burst";
  const pilot = createBot(build, { ...match, teamSize: match.mode.teamSize, slot: match.seat % match.mode.teamSize,
    seed: 71, lane: scene === "live-lane" ? "mid" : "bottom" });
  await tab.eval(game + ".locked = true");
  let tick = -1, began = 0, startTick = -1, most = 0, commands = 0, hits = 0;
  let selfId = -1;
  const samples: { tick: number; time: number; nearby: number; nearestAlly: number | null; hp: number; events: PlayerView["events"] }[] = [];
  const seconds = Number(process.env.FEEL_MATCH_SECONDS ?? 30);
  const deadline = Date.now() + 7 * 60_000;
  while (began ? Date.now() - began < seconds * 1000 : Date.now() < deadline) {
    const view = await tab.eval<PlayerView | null>(`(() => {const v=${game}.latest;return v && v.tick>${tick} ? v : null})()`);
    if (!view) { await sleep(20); continue; }
    tick = view.tick;
    if (view.winner !== null && !began) throw new Error("Match ended before a local team fight");
    const orders = pilot.onWindow(view);
    if (orders.length) {
      await tab.eval(`(() => {const g=${game}; for (const c of ${JSON.stringify(orders)}) g.send(c);})()`);
      commands += orders.length;
    }
    const ops = view.entities.filter(e => e.kind === "operative" && Math.hypot(e.x-view.self.x, e.y-view.self.y) < 15);
    const allies = ops.filter(e => e.team === view.team).length;
    const damage = view.events.filter(e => e.type === "damage" && ops.some(o => o.id === e.target) && ops.some(o => o.id === e.attacker));
    const nearbyStructure = view.structures.some(s => s.visible && s.status === "up" && Math.hypot(s.x - view.self.x, s.y - view.self.y) < 13
      && view.events.some(e => e.type === "damage" && (e.attacker === s.id || e.target === s.id)));
    const engaged = scene === "live-node" ? nearbyStructure : damage.length > 0 && (scene === "live-lane"
      || (allies >= 2 && ops.length-allies >= 2 && (scene !== "live-team" || ops.length >= 6)));
    if (!began && view.self.alive && engaged) {
      startTick = tick;
      selfId = view.self.id;
      await beginContactAudit(tab,scene);
      await recorder.begin(scene);
      began = Date.now();
      console.log("First local team fight", tick, allies, ops.length-allies);
    }
    if (began) {
      const distances = ops.filter(e => e.team === view.team && e.id !== view.self.id).map(e => Math.hypot(e.x-view.self.x,e.y-view.self.y));
      samples.push({ nearestAlly: distances.length ? Math.min(...distances) : null, tick, time: (Date.now()-began)/1000, nearby: ops.length, hp: view.self.integrity,
        events: view.events.filter(e => e.type === "damage" && (e.target === view.self.id || e.attacker === view.self.id || ops.some(o=>o.id===e.target))) });
      most = Math.max(most, ops.length); hits += damage.length; }
  }
  if (!began) throw new Error("No confirmed local two-versus-two engagement before timeout");
  const result = await recorder.finish(scene, scene);
  const audit = await endContactAudit(tab);
  writeFileSync(join(outDir, scene + "-frames.json"), JSON.stringify({ startMs: recorder.startMs, audit }, null, 2));
  writeFileSync(join(outDir, scene + ".json"), JSON.stringify({build,startTick, endTick:tick, peakNearbyOperatives:most,
    observedOperativeHits:hits, commands, samples, selfId, seat:match.seat, map:match.map.id, seconds:result.loudness.durationSec}, null, 2));
}
