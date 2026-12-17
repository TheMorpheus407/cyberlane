// SOUND_FEEL=all SOUND_OUT=tmp/remote-out/before node packages/client/scripts/recordSound.ts
import { beginContactAudit, endContactAudit } from "./recordFeelAudit.ts";
import { spawnSync } from "node:child_process";
import { writeFileSync } from "node:fs";
import { join } from "node:path";
import { createDrone, getEntity, ORDER_ATTACK, type Entity, type MatchContext, type World } from "@cyberlane/sim";
import { sleep, type Tab } from "./cdp.ts";
import type { SceneRecorder } from "./soundCapture.ts";

interface Match { ctx: MatchContext; world: World }
interface Fixture {
  tab: Tab;
  recorder: SceneRecorder;
  outDir: string;
  stage<T>(label: string, fn: (m: Match) => T): Promise<T>;
  put(e: Entity, x: number, y: number): void;
  stand(fn: ((m: Match) => void) | null): void;
}

export async function recordFeel({ tab, recorder, outDir, stage, put, stand }: Fixture, only: string): Promise<void> {
  const g = "window.__cyber.game()";
  const seat = await tab.eval<number>(g + ".match.seat");
  const results = [];
  await tab.waitFor(g + ".assetDebug().figures.some(f => f.seat === " + seat + " && !f.placeholder)", "own model", 30000);
  for (const id of ["duel", "lane", "eight", "gate", "wrecker"]) {
    if (only !== "all" && !only.split(",").includes(id)) continue;
    let armed = false;
    let heavy = false;
    let measuring = false;
    let peakAt = 0;
    const spot = await stage(id, m => {
      const ops = m.world.players.map(p => getEntity(m.world, p.entityId)!);
      const me = ops[seat];
      const foe = ops.find(e => e.team !== me.team)!;
      const enemy = foe.team as 0 | 1;
      const target = id === "gate" ? m.world.structures.find(e => e.team === enemy && e.subtype === "gate" && e.alive)!
        : id === "wrecker" ? getEntity(m.world, m.world.wrecker.entityId)!
          : id === "lane" ? createDrone(m.ctx, m.world, enemy, 0, "siege", 120, 26) : foe;
      if (!target || !target.alive) throw new Error("Missing staged target " + id);
      const objective = id === "gate" || id === "wrecker";
      const x = objective ? target.x : 120;
      const y = objective ? target.y : id === "eight" ? 125 : 26;
      const actors = id === "eight" ? ops : objective ? [me] : [me, foe];
      const positions = actors.map((e, i) => ({
        e, x: x + (e.team === me.team ? -1 : 1) * (id === "eight" ? 2.1 + (i % 2) * 1.6 : 2.8),
        y: y + (id === "eight" ? ((i % 4) - 1.5) * 2.1 : 0),
      }));
      if (id === "eight" || id === "lane") for (const team of [0, 1] as const) {
        for (let i = 0; i < 4; i++) createDrone(m.ctx, m.world, team, 0, i % 2 ? "ranged" : "melee", x + (team === me.team ? -3 : 3), y + 2 + i);
      }
      for (const { e } of positions) { e.alive = true; e.hp = e.maxHp; }
      const baseDamage = me.baseAtkDamage;
      const counter = objective ? target : foe;
      const counterDamage = counter.baseAtkDamage;
      let counterLanded = false;
      let previousSelf = me.maxHp;
      if (id === "gate") for (const st of m.world.structures) {
        if (st.team === target.team && st.lane === target.lane && st.tier < target.tier) st.alive = false;
      }
      const initialHp = target.maxHp;
      if (objective) target.vulnerable = true;
      let previousHp = initialHp;
      stand(({ world }) => {
        if (armed && previousSelf - me.hp >= me.maxHp * 0.15) counterLanded = true;
        previousSelf = me.hp;
        counter.baseAtkDamage = counter.atkDamage = armed && !counterLanded ? Math.max(counterDamage, me.maxHp * 0.28) : counterDamage;
        for (const pos of positions) if (pos.e.alive) {
          put(pos.e, pos.x, pos.y);
          if (id === "eight" && pos.e !== me) {
            if (pos.e !== target) pos.e.hp = pos.e.maxHp;
            const opponent = positions.find(p => p.e.team !== pos.e.team && Math.abs(p.y - pos.y) < 1);
            if (opponent) { pos.e.order = ORDER_ATTACK; pos.e.targetId = opponent.e.id; }
          }
        }
        if (target.alive && id === "lane") put(target, x + 2, y);
        if (armed && !objective) { counter.order = ORDER_ATTACK; counter.targetId = me.id; }
        if (target.alive && !armed) target.hp = initialHp;
        if (!armed && !measuring) me.hp = me.maxHp;
        if (previousHp - target.hp >= initialHp * 0.15 && heavy && !peakAt) peakAt = Date.now();
        previousHp = target.hp;
        if (!target.alive) { me.baseAtkDamage = me.atkDamage = baseDamage; return; }
        if (objective) target.vulnerable = true;
        me.order = ORDER_ATTACK;
        me.targetId = target.id;
        me.baseAtkDamage = me.atkDamage = heavy ? initialHp * (objective ? 8 : 0.43) : baseDamage;
        if (!armed) me.atkReadyTick = world.tick + 8;
        if (heavy && peakAt) me.baseAtkDamage = me.atkDamage = baseDamage;
      });
      return { x, y, baseDamage, counterId: counter.id, counterDamage };
    });
    await tab.eval(`${g}.debugCamera(${spot.x},${spot.y},24)`);
    await sleep(850);
    await tab.eval(`${g}.debugCamera(${spot.x},${spot.y},24,true)`);
    await sleep(750);
    if (id === "eight") {
      await tab.send("Emulation.setDeviceMetricsOverride", { width: 1600, height: 900, deviceScaleFactor: 1, mobile: false });
      await sleep(1200);
      measuring = true;
      const sample = await tab.eval<{ fps: number; renderer: string }>(`new Promise(resolve => {
        const game=${g}, first=game.perf.frames, start=performance.now();
        setTimeout(() => { const gl=game.renderer.getContext(), ext=gl.getExtension("WEBGL_debug_renderer_info");
          resolve({fps:(game.perf.frames-first)*1000/(performance.now()-start),renderer:ext && gl.getParameter(ext.UNMASKED_RENDERER_WEBGL)}); }, 5000);
      })`);
      const visible = await tab.eval<number>(g + ".assetDebug().figures.filter(f => f.onScreen && !f.placeholder).length");
      if (visible !== 8) throw new Error("Eight-Operative sample has " + visible + " visible models");
      results.push({ ...sample, width: 1600, height: 900, visible });
      const snap = await tab.send<{ data: string }>("Page.captureScreenshot", { format: "jpeg", quality: 90 });
      measuring = false;
      writeFileSync(join(outDir, "eight-900.jpg"), Buffer.from(snap.data, "base64"));
      await tab.send("Emulation.setDeviceMetricsOverride", { width: 1920, height: 1080, deviceScaleFactor: 1, mobile: false });
      await sleep(400);
    }
    // Let the final pre-roll refill pass through the interpolator before camera and PCM start.
    measuring = true;
    await sleep(240);
    await tab.eval(g + ".combat.numbers.clear()");
    await beginContactAudit(tab,id);
    await recorder.begin(id);
    const start = Date.now();
    armed = true;
    await sleep(1800);
    heavy = true;
    await sleep(2800);
    if (!peakAt) throw new Error("Heavy hit missing in " + id);
    await stage("restore damage", m => {
      const me = getEntity(m.world, m.world.players[seat].entityId)!;
      const counter = getEntity(m.world, spot.counterId);
      me.baseAtkDamage = me.atkDamage = spot.baseDamage;
      if (counter) counter.baseAtkDamage = counter.atkDamage = spot.counterDamage;
      stand(null);
    });
    const scene = await recorder.finish(id, id);
    const audit = await endContactAudit(tab);
    if (audit) writeFileSync(join(outDir,id+"-frames.json"),JSON.stringify({ startMs: recorder.startMs, audit },null,2));
    const peak = (peakAt - start) / 1000 + 0.15;
    const slow = spawnSync("ffmpeg", ["-y", "-loglevel", "error", "-ss", String(Math.max(0, Math.min(scene.loudness.durationSec - 3, peak - 1.5))), "-i", join(outDir, id + ".mp4"), "-filter_complex", "[0:v]trim=duration=3,setpts=10*(PTS-STARTPTS),fps=24[v];[0:a]atrim=duration=3,asetpts=PTS-STARTPTS,atempo=0.5,atempo=0.5,atempo=0.5,atempo=0.8[a]", "-map", "[v]", "-map", "[a]", "-c:v", "libx264", "-threads", "4", "-preset", "veryfast", "-crf", "23", "-c:a", "aac", join(outDir, id + "-slow.mp4")], { encoding: "utf8" });
    if (slow.status !== 0) throw new Error(slow.stderr);
    results.push({ id, peak, frames: scene.frames, seconds: scene.loudness.durationSec });
    writeFileSync(join(outDir, "capture-" + only + ".json"), JSON.stringify(results, null, 2));
    console.log(id, peak.toFixed(2), scene.frames);
  }
}
