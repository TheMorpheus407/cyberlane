// Native screenshots of events outside the five comparison clips.
import { writeFileSync } from "node:fs";
import { join } from "node:path";
import { applyDamage, getEntity, type Entity, type MatchContext, type World } from "@cyberlane/sim";
import { sleep, type Tab } from "./cdp.ts";
import type { SceneRecorder } from "./soundCapture.ts";

type Match = { ctx: MatchContext; world: World };

export async function verifyStack(tab: Tab, out: string, stage: <T>(what: string, fn: (m: Match) => T) => Promise<T>,
  put: (unit: Entity, x: number, y: number) => void, stand: (pin: ((m: Match) => void) | null) => void): Promise<void> {
  const g = "window.__cyber.game()";
  const seat = await tab.eval<number>(g + ".match.seat");
  const pin = ({ world }: Match) => {
    const local = getEntity(world, world.players[seat].entityId)!;
    for (const player of world.players) {
      const unit = getEntity(world, player.entityId)!;
      if (unit.team === local.team) put(unit, 120, 26);
    }
  };
  stand(pin);
  try {
    await stage("coincident allied Operatives", pin);
    await tab.eval(g + ".debugCamera(120,26,24)");
    await tab.waitFor(g + ".assetDebug().figures.filter(f=>f.onScreen && !f.placeholder).length >= 4", "four allied models");
    // The rule core separates the staged server positions. Force the presentation-only worst case here.
    await tab.eval(`(() => {const g=window.__cyber.game(), sync=g.units.sync;
      window.restoreStack=()=>{g.units.sync=sync;};
      g.units.sync=function(list,id,...args) {
        const local=list.find(s=>s.e.id===id);
        if(local)for(const s of list)if(s.e.kind==="operative" && s.e.team===local.e.team){
          s.x=local.x;s.y=local.y;s.dx=0;s.dy=0;
        }
        return sync.call(this,list,id,...args);
      };})()`);
    await sleep(600);
    for (const deficiency of ["none", "deuteranopia", "achromatopsia"]) {
      await tab.send("Emulation.setEmulatedVisionDeficiency", { type: deficiency });
      await sleep(120);
      const shot = await tab.send<{ data: string }>("Page.captureScreenshot", { format: "jpeg", quality: 94 });
      writeFileSync(join(out, "stack-" + deficiency + ".jpg"), Buffer.from(shot.data, "base64"));
    }
    const figures = await tab.eval<{ x: number; y: number }[]>(g + ".assetDebug().figures.filter(f=>f.onScreen && !f.placeholder && f.team===" + g + ".latest.team)");
    if (figures.length !== 4 || figures.some(f => f.x !== figures[0].x || f.y !== figures[0].y)) throw new Error("Expected four models at exactly one point");
    writeFileSync(join(out, "stack.json"), JSON.stringify(figures, null, 2));
    const preferences = await tab.eval(`(() => {
      const g=window.__cyber.game(), self=g.latest.self.id, target=g.lastPos.get(self);
      const outcomes=[], hit=g.rig.impact, original={...g.settings};
      let impulses=0;
      g.rig.impact=()=>{impulses++;};
      try {
        for(const [damageNumbers,screenShake,reducedMotion] of [[true,true,false],[false,false,false],[true,true,true]]) {
          Object.assign(g.settings,{damageNumbers,screenShake,reducedMotion});
          g.combat.numbers.clear(); impulses=0;
          g.combat.damage({type:"damage",sourceKind:"basicAttack",attacker:999999,target:self,amount:200},target,
            {...target,x:target.x-2,team:"B"},self,undefined,undefined,performance.now(),g.rig);
          const count=g.combat.numbers.model.labels.length;
          if(!!count!==damageNumbers || !!impulses!==(screenShake && !reducedMotion))throw Error("Combat preference mismatch");
          outcomes.push({damageNumbers,screenShake,reducedMotion,count,impulses});
        }
      } finally {Object.assign(g.settings,original);g.rig.impact=hit;}
      return outcomes;
    })()`);
    writeFileSync(join(out, "settings.json"), JSON.stringify(preferences, null, 2));
  } finally {
    await tab.eval("window.restoreStack?.(); delete window.restoreStack");
    await tab.send("Emulation.setEmulatedVisionDeficiency", { type: "none" });
    stand(null);
  }
}
export async function verifyObjectives(tab: Tab, recorder: SceneRecorder, out: string, stage: <T>(what: string, fn: (m: Match) => T) => Promise<T>,
  put: (unit: Entity, x: number, y: number) => void, stand: (pin: ((m: Match) => void) | null) => void): Promise<void> {
  const g = "window.__cyber.game()";
  const seat = await tab.eval<number>(g + ".match.seat");
  const self = (m: Match) => getEntity(m.world, m.world.players[seat].entityId)!;
  for (const kind of ["node", "relay", "core"]) {
    const position = await stage(kind, m => {
      const me = self(m);
      const body = kind === "relay" ? getEntity(m.world, m.world.relay.entityId)
        : m.world.structures.find(s => s.team !== me.team && s.subtype === (kind === "node" ? "outer" : "core"));
      if (!body) throw new Error("missing " + kind);
      // Keep a living observer in vision through the threshold, the attack and the final packet.
      stand(next => {
        const viewer = self(next);
        viewer.alive = true;
        viewer.hp = viewer.maxHp;
        put(viewer, body.x - 2, body.y + 1);
      });
      put(me, body.x - 2, body.y + 1);
      return { x: body.x, y: body.y, id: body.id };
    });
    await sleep(800);
    await tab.eval(`${g}.debugCamera(${position.x},${position.y},24)`);
    await sleep(400);
    await tab.waitFor(`${g}.rig.toScreen(${position.x}, 2, ${position.y}, 2, 2).visible`, kind + " on camera");
    if (kind === "node") {
      await tab.waitFor("document.querySelector('[data-threat=structure_lock]')", "persistent lock", 6000);
      const other = await tab.eval<boolean>("Array.from(document.querySelectorAll('.audio-edge')).some(e=>e.textContent==='TOWER LOCK')");
      if (other) throw new Error("Duplicate structure warning");
      const shot = await tab.send<{ data: string }>("Page.captureScreenshot", { format: "jpeg", quality: 92 });
      writeFileSync(join(out, "lock.jpg"), Buffer.from(shot.data, "base64"));
      await tab.eval(`(() => {
        const g=window.__cyber.game(), node=g.structures.visuals.find(v=>v.id===${position.id});
        const rows=[], cues=[], apply=node.model.apply, play=g.audio.play;
        node.model.apply=function(pose,...rest){
          const clip=pose.layers.find(l=>l.clip==="damaged");
          if(clip && rows.length<25)rows.push({frame:g.perf.frames,weight:clip.weight,time:clip.time});
          return apply.call(this,pose,...rest);
        };
        g.audio.play=function(req){if(req.id==="structure_hit")cues.push(g.perf.frames);return play.call(this,req);};
        window.finishThreshold=()=>{g.audio.play=play;node.model.apply=apply;return {rows,cues};};
      })()`);
      await recorder.begin("node-threshold");
      await sleep(950);
      await stage("cross the visible Node threshold", m => {
        const node = getEntity(m.world, position.id)!;
        node.hp = 0.48 * node.maxHp;
      });
      await sleep(850);
      await recorder.finish("node-threshold", "Defense Node at half integrity");
      const threshold = await tab.eval<{rows:{weight:number}[];cues:number[]}>("window.finishThreshold()");
      if (threshold.rows.filter(row => row.weight > 0 && row.weight < 1).length < 3 || !threshold.cues.length) throw new Error("Missing Node transition frames or metal cue");
      writeFileSync(join(out, "node-threshold.json"), JSON.stringify(threshold, null, 2));
    }
    const count = kind === "relay" ? "relay" : "structureDestroyed";
    const before = await tab.eval<number>(`${g}.vfx.counts.${count} ?? 0`);
    await stage("confirm " + kind, m => {
      const me = self(m);
      const body = getEntity(m.world, position.id)!;
      put(me, body.x - 1, body.y + 1);
      if (kind === "relay") {
        m.world.relay.capTeam = me.team;
        m.world.relay.capTicks = m.ctx.rules.relay.captureTicks - 1;
        return;
      }
      body.vulnerable = true;
      applyDamage(m.ctx, m.world, body, {
        targetId: body.id, amount: body.hp * 12, type: "kinetic", sourceKind: "basicAttack",
        attackerId: me.id, attackerTeam: me.team, attackerSeat: seat, programId: null, tick: m.world.tick
      });
    });
    await tab.waitFor(`(${g}.vfx.counts.${count} ?? 0) > ${before}`, kind + " event", 15000);
    if (kind === "core" && await tab.eval<boolean>("!!document.querySelector('.end-back')")) throw new Error("Core burst obscured by result");
    const shot = await tab.send<{ data: string }>("Page.captureScreenshot", { format: "jpeg", quality: 92 });
    writeFileSync(join(out, kind + ".jpg"), Buffer.from(shot.data, "base64"));
    if (kind === "core") await tab.waitFor("document.querySelector('.end-back')", "result after visible core fall");
  }
  stand(null);
}
