import { writeFileSync } from "node:fs";
import { join } from "node:path";
import { applyDamage, createDrone, dropPickup, getEntity, grantBuff, ORDER_ATTACK, spawnMech, type Entity } from "@cyberlane/sim";
import { sleep } from "./cdp.ts";
import { beginField, fieldCamera, fieldStill, finishField, game, type FieldFixture } from "./fieldCapture.ts";
import { recordFieldPrograms } from "./recordFieldPrograms.ts";

async function takeStructure(f: FieldFixture, id: string, seat: number): Promise<void> {
  const [kind, side, distance] = id.split("-");
  const team = side === "A" ? 0 : 1;
  let released = false;
  let exposed = kind !== "core";
  const { x, y, handle, attacker } = await f.stage(id, ({ world }) => {
    const me = getEntity(world, world.players[seat].entityId)!;
    const source = me.team !== team ? me : world.players.map(p => getEntity(world,p.entityId)!).find(e => e.team !== team)!;
    const target = world.structures.find(e => e.team === team && e.subtype === (kind === "node" ? "outer" : kind) && e.alive)!;
    if (!target) throw Error("Missing structure " + id);
    for (const s of world.structures) {
      if (kind === "core" && s.team === team && s.subtype === "gate") {
        s.alive = true; s.hp = s.maxHp; s.restoreTick = -1;
      } else if (kind !== "core" && s.team === team && s.lane === target.lane && s.tier < target.tier) {
        s.alive = false;
        s.restoreTick = world.tick + 900;
      }
    }
    const dx = team === 0 ? 1 : -1;
    const stand = () => {
      f.put(source, target.x + dx * 4.5, target.y + 1);
      source.hp = source.maxHp;
      if (source !== me) { f.put(me, target.x + dx * 4, target.y - 2); me.hp = me.maxHp; }
      if (target.alive) {
        target.vulnerable = exposed;
        source.order = ORDER_ATTACK;
        source.targetId = target.id;
        if (!released) target.hp = target.maxHp;
      }
    };
    stand(); f.stand(stand);
    return { x: target.x, y: target.y, handle: target.id, attacker: source.id };
  });
  const framing = kind === "core" ? 2.65 : kind === "node" ? 2.15 : 1.25;
  await fieldCamera(f.tab, x, y-framing, Number(distance));
  await beginField(f,id);
  if (kind === "core") {
    await sleep(750);
    await f.stage("expose the Core", ({ctx,world}) => {
      const gate = world.structures.find(s => s.team === team && s.subtype === "gate" && s.alive)!;
      const source = getEntity(world,attacker)!;
      gate.vulnerable = true;
      applyDamage(ctx,world,gate,{targetId:gate.id,amount:gate.maxHp*10,type:"kinetic",sourceKind:"basicAttack",
        attackerId:source.id,attackerTeam:source.team,attackerSeat:source.seat,programId:null,tick:world.tick});
      exposed = true;
    });
    await sleep(900);
  }
  released = true;
  await sleep(1100);
  const strike = (fraction: number) => f.stage(id + " damage", ({ctx,world}) => {
    const target = getEntity(world, handle)!;
    const source = getEntity(world, attacker)!;
    applyDamage(ctx,world,target,{ targetId: handle, amount: target.maxHp * fraction, type: "kinetic",
      sourceKind: "basicAttack", attackerId: source.id, attackerTeam: source.team, attackerSeat: source.seat, programId: null, tick: world.tick });
    if (fraction > 1 && target.hp > 0) throw Error(id + " survived the final hit");
  });
  await fieldStill(f,id);
  if (process.env.FIELD_STILLS === "1") return finishField(f,id);
  await strike(0.72);
  await sleep(1100);
  await strike(8);
  await sleep(kind === "core" ? 4100 : 2300);
  await finishField(f,id);
}

async function takeUnit(f: FieldFixture, id: string, seat: number): Promise<void> {
  const [kind, side, zoom] = id.split("-");
  if (kind === "buffs") {
    await takePickups(f,id,seat);
    return;
  }
  if (kind === "wave") {
    await takeWave(f,id,seat);
    return;
  }
  let poseForStill = false;
  const { x, y, handle, attackerId } = await f.stage(id, ({ctx,world}) => {
    const me = getEntity(world,world.players[seat].entityId)!;
    let target: Entity;
    if (kind === "relay") {
      target = getEntity(world, world.relay.entityId)!;
      const team = side === "B" ? 1 : 0;
      const actors = world.players.map(p => getEntity(world,p.entityId)!);
      const captor = actors.find(e => e.team === team)!;
      world.relay.owner = -1; world.relay.lockedUntil = 0;
      world.relay.capTeam = team;
      world.relay.capTicks = Math.max(0, ctx.rules.relay.captureTicks - ctx.rules.tickRate * 3);
      const stand = () => {
        for (const e of actors) if (e !== captor) f.put(e,target.x+8+(e.seat%2),target.y+2);
        f.put(captor,target.x+1.4,target.y+1.1);
        captor.hp=captor.maxHp;
      };
      stand(); f.stand(stand);
      return {x:target.x,y:target.y,handle:target.id,attackerId:captor.id};
    }
    if (kind === "march") {
      target = spawnMech(ctx,world,side==="A"?0:1,0,119,26);
    } else {
      target = world.entities.find(e => e.kind === "neutral" && e.subtype === kind)!;
      if (target && !target.alive) { target.alive=true; target.hp=target.maxHp; }
    }
    if (!target) throw Error("No live unit " + id);
    const x=target.x, y=target.y;
    const attacker = target.team === me.team ? world.players.map(p=>getEntity(world,p.entityId)!).find(e=>e.team!==me.team)! : me;
    f.put(me,x-4,y+1);
    const begin = world.tick;
    f.stand(({world:w}) => {
      const offset = Math.min(5.7,3.2+Math.max(0,(w.tick-begin)/ctx.rules.tickRate-1)*0.62);
      f.put(attacker,x-offset,y+1);
      attacker.hp=attacker.maxHp;
      attacker.order=ORDER_ATTACK; attacker.targetId=target.id;
      if (!target.alive) return;
      target.hp=target.maxHp;
      target.order=ORDER_ATTACK; target.targetId=attacker.id;
      if (poseForStill) {
        f.put(target,x,y);
        target.order=attacker.order=0;
        target.targetId=attacker.targetId=-1;
      }
    });
    return {x,y,handle:target.id,attackerId:attacker.id};
  });
  await fieldCamera(f.tab,["hounds","discs","strays","vendor"].includes(kind) ? x-2 : x,kind === "relay" ? y-1.9 : y,Number(zoom ?? 19));
  await beginField(f,id);
  await sleep(kind === "relay" ? 5200 : 3200);
  if (process.env.FIELD_STILLS === "1" && kind !== "relay") {
    poseForStill=true;
    await sleep(450);
  }
  await fieldStill(f,id);
  if (kind === "wrecker" || kind === "march") await f.stage(id + " takedown", ({ctx,world}) => {
    const target=getEntity(world,handle)!, attacker=getEntity(world,attackerId)!;
    applyDamage(ctx,world,target,{targetId:handle,amount:target.maxHp*10,type:"kinetic",sourceKind:"basicAttack",
      attackerId,attackerTeam:attacker.team,attackerSeat:attacker.seat,programId:null,tick:world.tick});
  });
  await sleep(kind === "wrecker" || kind === "march" ? 2550 : 1350);
  await finishField(f,id);
}

async function takeWave(f: FieldFixture,id: string,seat: number): Promise<void> {
  const x=120,y=26;
  let settle=false;
  await f.stage(id,({ctx,world})=>{
    const own=getEntity(world,world.players[seat].entityId)!;
    const foe=world.players.map(p=>getEntity(world,p.entityId)!).find(e=>e.team!==own.team)!;
    const pairs=(["melee","ranged","siege"] as const).map((kind,i)=>
      ([0,1] as const).map(side=>createDrone(ctx,world,side,0,kind,x+(side?3:-3),y+(i-1)*2.25)));
    const stand=()=>{
      f.put(own,x-5,y+3.2);f.put(foe,x+5,y+3.2);
      own.hp=own.maxHp;foe.hp=foe.maxHp;
      for (const [row,pair] of pairs.entries()) for (const [side,drone] of pair.entries()) {
        drone.hp=drone.maxHp;
        drone.order=ORDER_ATTACK;
        drone.targetId=pair[1-side].id;
        if (settle) {
          f.put(drone,x+(side?1:-1)*2.2,y+(row-1)*2.25);
          drone.order=0;drone.targetId=-1;
        }
      }
    };
    stand();f.stand(stand);
  });
  await fieldCamera(f.tab,x,y,Number(id.split("-")[2] ?? 19));
  await beginField(f,id);
  await sleep(2800);
  settle=process.env.FIELD_STILLS==="1";
  await sleep(550);
  await fieldStill(f,id);
  await sleep(1300);
  await finishField(f,id);
}

async function takePickups(f: FieldFixture,id: string,seat: number): Promise<void> {
  const x=120,y=26;
  await f.stage(id,({ctx,world})=>{
    const player=world.players[seat], own=getEntity(world,player.entityId)!;
    const foe=world.players.map(p=>getEntity(world,p.entityId)!).find(e=>e.team!==own.team)!;
    grantBuff({ctx,world},player,"ESCORT",world.tick+900);
    const stand=()=>{
      for(const p of world.players) {
        const e=getEntity(world,p.entityId)!;
        if(e===own || e===foe)continue;
        f.put(e,x+16+p.seat,y+5);
      }
      f.put(own,x-3.8,y+3.6);f.put(foe,x+3.8,y+3.6);
      own.hp=own.maxHp;foe.hp=foe.maxHp;
      own.order=foe.order=ORDER_ATTACK;own.targetId=foe.id;foe.targetId=own.id;
    };
    stand();f.stand(stand);
    for(const [i,buff] of ["BITE","ESCORT","OVERCLOCK"].entries()) dropPickup(ctx,world,buff,x+(i-1)*3,y-1.2,0,-1);
  });
  await fieldCamera(f.tab,x,y,Number(id.split("-")[2] ?? 19));
  await f.tab.waitFor(game+".objectivesDebug().pickups.filter(p=>p.onScreen).length >= 3","three visible buff tokens",12000);
  await beginField(f,id);
  await sleep(2300);
  await fieldStill(f,id);
  await sleep(1900);
  await finishField(f,id);
}

export async function recordField(f: FieldFixture): Promise<void> {
  const seat = await f.tab.eval<number>(game+".match.seat");
  await f.tab.waitFor(game + ".assetDebug().figures.some(f => !f.placeholder)", "figure stream",30000);
  if (process.env.FIELD_CASES === "transfer") {
    const measure = async (visit: string) => {
      await f.tab.waitFor(game + ".worldDebug().glb.files >= 30", "initial world stream",45000);
      await f.tab.waitFor("performance.now()-Math.max(...performance.getEntriesByType('resource').map(e=>e.responseEnd))>2800",
        "completed asset responses",45000);
      const resources = await f.tab.eval(`[...performance.getEntriesByType("navigation"),...performance.getEntriesByType("resource")]
        .filter(e=>e.name.startsWith(location.origin+"/")).map(e=>({path:new URL(e.name).pathname,body:e.encodedBodySize,wire:e.transferSize}))`);
      writeFileSync(join(f.outDir, visit + "-match.json"),JSON.stringify(resources,null,2));
    };
    await measure("cold");
    if (process.env.FIELD_WARM === "1") {
      // A fresh document resumes this guest session with the same HTTP cache and asset URLs.
      const url = await f.tab.eval<string>("location.href");
      await f.tab.send("Page.navigate", { url: "about:blank" });
      await f.tab.waitFor("location.href === 'about:blank'", "leave first document",10000);
      await f.tab.send("Page.navigate", { url });
      await f.tab.waitFor("window.__cyber?.inGame && window.__cyber.game()?.debug().tick > 4","resumed field match",30000);
      await measure("warm");
    }
    return;
  }
  for (const id of (process.env.FIELD_CASES ?? "").split(",").filter(Boolean)) {
    if (/^(core|node|gate)-[AB]-(19|33)$/.test(id)) await takeStructure(f,id,seat);
    else if (id.startsWith("program-")) await recordFieldPrograms(f,id,seat);
    else await takeUnit(f,id,seat);
  }
}
