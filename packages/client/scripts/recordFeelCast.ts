import { join } from "node:path";
import { writeFileSync } from "node:fs";
import { BUILDS } from "@cyberlane/botclient";
import { commitBuild, getEntity, ORDER_ATTACK, ORDER_NONE, type Entity, type MatchContext, type World } from "@cyberlane/sim";
import { beginContactAudit, endContactAudit } from "./recordFeelAudit.ts";
import { sleep, type Tab } from "./cdp.ts";
import type { SceneRecorder } from "./soundCapture.ts";

type Match = { ctx: MatchContext; world: World };

export async function recordCast(tab: Tab, recorder: SceneRecorder, out: string,
  stage: <T>(label: string, fn: (match: Match) => T) => Promise<T>,
  put: (unit: Entity, x: number, y: number) => void, stand: (fn: ((match: Match) => void) | null) => void) {
  const g = "window.__cyber.game()";
  const seat = await tab.eval<number>(g + ".match.seat");
  let counter = false;
  await stage("equip Spike and face the rival", ({ ctx, world }) => {
    const player = world.players[seat], local = getEntity(world, player.entityId)!;
    const rival = getEntity(world, world.players.find(p => p.team !== player.team)!.entityId)!;
    const item = BUILDS.burst.opening.find(i => "program" in i && i.program.id === "spike");
    if (!item || !("program" in item)) throw Error("Spike missing from Burst opening");
    const spawn = ctx.bases[player.team].spawns[player.slot];
    put(local, spawn.x, spawn.y);
    player.credits = 100000;
    const quote = commitBuild(ctx, world, seat, { augments: {}, programs: [item.program] });
    if (!quote.ok) throw Error("Spike build refused: " + quote.reason);
    const spike = player.programs.find(p => p.prog.id === "spike")!;
    spike.charges = spike.prog.maxCharges;
    local.hp = local.maxHp;
    local.bw = local.bwMax;
    stand(() => {
      put(local, 117.2, 26); put(rival, 122.8, 26);
      local.atkReadyTick = world.tick + 50;
      local.order = ORDER_NONE;
      if (!counter) { rival.atkReadyTick = world.tick + 6; rival.order = ORDER_NONE; }
      else { rival.order = ORDER_ATTACK; rival.targetId = local.id; }
    });
  });
  await tab.eval(g + ".debugCamera(120,26,24)");
  await sleep(1350);
  await beginContactAudit(tab,"cast");
  await recorder.begin("cast");
  await sleep(550);
  await tab.eval(`(() => {const g=${g}, v=g.latest, enemy=v.entities.find(e=>e.kind==="operative" && e.team!==v.team && Math.abs(e.x-122.8)<1);
    if(!enemy)throw Error("Rival missing");g.send({type:"cast",program:"spike",target:enemy.id});})()`);
  await sleep(950);
  await stage("ready the innate Uplink", ({ world }) => {
    const player = world.players[seat];
    const uplink = player.programs.find(state => state.prog.id === "uplink");
    if (!uplink) throw Error("The fixture needs the innate Uplink");
    uplink.charges = Math.max(1, uplink.prog.maxCharges);
    const local = getEntity(world, player.entityId)!;
    local.bw = local.bwMax;
  });
  await tab.eval(`(() => {
    const g=${g}, toast=g.hud.toast, observations={ active: [], interrupted: [] };
    const track=()=>{ if(!window.stopRecallAudit)return;
      const active=g.uplinkByUnit.has(g.latest.self.id);
      if(active!==observations.active.at(-1)?.active) observations.active.push({active,frame:g.perf.frames,wall:Date.now()});
      requestAnimationFrame(track);
    };
    g.hud.toast=function(message) {
      if(/uplink.*interrupted/i.test(message)) observations.interrupted.push({frame:g.perf.frames,wall:Date.now()});
      return toast.call(this,message);
    };
    window.stopRecallAudit=()=>{g.hud.toast=toast;delete window.stopRecallAudit;return observations;};
    track();g.send({type:"cast",program:"uplink"});
  })()`);
  await tab.waitFor(g + ".uplinkByUnit.has(" + g + ".latest.self.id)", "visible Recall before the interrupt", 1800);
  await sleep(1100);
  counter = true;
  await sleep(1550);
  stand(null);
  await recorder.finish("cast", "Spike and a basic shot interrupting Recall");
  const audit = await endContactAudit(tab) as {firstFrame: number; contacts: { ownTarget: boolean; frame: number }[]};
  const recall = await tab.eval<{active: { active: boolean }[]; interrupted: { frame: number }[]}>("window.stopRecallAudit()");
  writeFileSync(join(out,"cast-frames.json"), JSON.stringify({ startMs:recorder.startMs, audit, recall },null,2));
  const incoming = audit.contacts.find(hit => hit.ownTarget);
  if (!incoming || recall.interrupted.length !== 1 || recall.interrupted[0].frame !== audit.firstFrame + incoming.frame ||
      recall.active.filter(sample => sample.active).length !== 1) {
    throw Error("The channel must break once, on the incoming contact frame");
  }
}
