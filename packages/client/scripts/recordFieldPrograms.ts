import { BLOCKS, castProgram, compileProgram, equipPrograms, getEntity, ORDER_ATTACK } from "@cyberlane/sim";
import { beginField, fieldCamera, fieldStill, finishField, type FieldFixture } from "./fieldCapture.ts";
import { sleep } from "./cdp.ts";

const blocks: Record<string, object> = {
  turret: { block: "wld.turret", range: 8, attackRange: 7, integrity: 350, amount: 28, aps: 1.5, seconds: 12, maxActive: 1 },
  pet: { block: "wld.pet", integrity: 350, moveSpeed: 5, attackRange: 2, amount: 28, aps: 1, seconds: 12 },
  clone: { block: "wld.clone", damageShare: 0.4, damageTakenMul: 2, seconds: 12, integrity: 350 },
  decoy: { block: "wld.decoy", distance: 5, seconds: 6, integrity: 350 },
  wall: { block: "wld.wall", range: 8, width: 6, seconds: 6, integrity: 180 },
  enclosure: { block: "wld.enclosure", range: 8, radius: 3, seconds: 6, integrity: 180 },
  portal: { block: "mob.portal", range: 8, radius: 1.5, seconds: 12, twoWay: true, bothTeams: false },
  pickup: { block: "wld.pickup", range: 8, radius: 1, seconds: 12, who: "ally", onPickup: [{ block: "def.heal", amount: 40 }] },
  brush: { block: "ter.brush", range: 8, radius: 2, seconds: 12, maxActive: 1 },
  ward: { block: "vis.remote_view", range: 8, vision: 8, seconds: 12, integrity: 180, maxActive: 1 },
  trap: { block: "wld.trap", range: 8, radius: 1, revealRange: 3, onTrigger: [{ block: "dmg.direct", amount: 45, type: "override" }] },
};

export async function recordFieldPrograms(f: FieldFixture, id: string, seat: number): Promise<void> {
  // Supports `program-<kind>` (Team A, 19m) and `program-<kind>-<A|B>-<19|33>`.
  const parts = id.split("-");
  const kind = parts[1];
  const side = parts[2] === "B" ? "B" : "A";
  const dist = Number(parts[3] ?? 19);
  const block = blocks[kind];
  if (!block) throw Error("Unknown field Program " + kind);
  const laneStation = { turret:0, pet:1, clone:2, decoy:0, wall:1, enclosure:2, portal:0, brush:1, ward:0, trap:1, pickup:2 };
  const x = 105 + 15 * laneStation[kind as keyof typeof laneStation], y = 26;
  const progId = id.toLowerCase();
  const def = { id: progId, root: { block: "act.active", charges: { block: "act.charges", max: 1,
    sources: [{ block: "rch.time", seconds: 10 }] }, do: [block] } };
  let inspectDouble = false;
  let castDone = false;
  let castTick = 0;
  let casterSeat = seat;
  await f.stage(id, (m) => {
    // Cleanly sweep lingering summons, sensors, and program zones from prior scenes so Clone never leaks into Decoy/Ward!
    for (const e of m.world.entities) {
      if (e.kind === "sensor" || (e.kind === "drone" && ["turret", "pet", "clone", "decoy"].includes(e.subtype)) || e.kind === "zone") {
        e.alive = false;
        e.removed = true;
      }
    }
    const wantTeam = side === "B" ? 1 : 0;
    const player = m.world.players.find(p => getEntity(m.world, p.entityId)?.team === wantTeam) ?? m.world.players[seat];
    casterSeat = player.seat;
    const owner = getEntity(m.world, player.entityId)!;
    const me = getEntity(m.world, m.world.players[seat].entityId)!;
    const foe = m.world.players.map(p => getEntity(m.world, p.entityId)!).find(e => e.team !== owner.team && e.alive)!;
    const compiled = compileProgram(def, BLOCKS, m.ctx.rules.programs);
    if (!compiled.program) throw Error(compiled.errors.join(", "));
    equipPrograms(m, player, [compiled.program]);
    player.programs[0].charges = 1;
    const stand = () => {
      const elapsed = castDone ? (m.world.tick - castTick) / m.ctx.rules.tickRate : 0;
      if (kind === "portal" && castDone) {
        // Release owner once portal opens so mob.portal actually teleports owner from entry (x-3, y) to exit (x, y)!
        // Keep foe slightly clear of the exit pad so both rings and owner's warp read cleanly.
        f.put(foe, x + 2.6, y + 1.0);
      } else if (kind === "turret" && castDone && process.env.FIELD_STILLS !== "1") {
        // Arc foe smoothly around the turret during film capture to showcase live head tracking and barrel recoil.
        f.put(owner, x - 3.2, y);
        const ang = -0.55 + Math.sin(elapsed * 1.15) * 1.15;
        f.put(foe, x + Math.cos(ang) * 2.8, y + Math.sin(ang) * 2.4);
      } else {
        f.put(owner, x - 3, y);
        f.put(foe, x + (kind === "decoy" ? 3.6 : 2), y + (kind === "decoy" ? 2.4 : 1));
      }
      if (me !== owner && me !== foe) { f.put(me, x - 1.5, y + 3.2); me.hp = me.maxHp; }
      // Keep unscripted lane waves and extra bots out of the showcase frame so Program readability is unobstructed.
      for (const e of m.world.entities) {
        if (!e.alive || e === owner || e === foe || e === me) continue;
        if (Math.hypot(e.x - x, e.y - y) < 10) {
          if (e.kind === "operative") f.put(e, x + 22, y + 8);
          else if (e.kind === "drone" && ["melee", "ranged", "siege"].includes(e.subtype)) {
            e.alive = false;
            e.removed = true;
          }
        }
      }
      if (inspectDouble) {
        const double = m.world.entities.find(e => e.alive && e.kind === "drone" && e.subtype === kind);
        if (double) f.put(double, x, y - 0.9);
      }
      owner.hp = owner.maxHp; foe.hp = foe.maxHp;
      owner.order = foe.order = ORDER_ATTACK;
      owner.targetId = foe.id; foe.targetId = owner.id;
    };
    stand(); f.stand(stand);
  });
  await fieldCamera(f.tab, x, y, dist);
  await beginField(f,id);
  await sleep(650);
  await f.stage(id + " cast", m => {
    const reason = castProgram(m, casterSeat, { program: progId, x, y });
    if (reason) throw Error(id + " cast failed: " + reason);
    castDone = true;
    castTick = m.world.tick;
  });
  await sleep(3400);
  if (process.env.FIELD_STILLS === "1" && (kind === "clone" || kind === "decoy")) {
    inspectDouble = true;
    await sleep(200);
  }
  await fieldStill(f,id);
  await finishField(f,id);
}
