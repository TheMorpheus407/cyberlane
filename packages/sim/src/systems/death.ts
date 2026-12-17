// Deaths of a tick, in id order: state changes, rewards, and the end of the match.
import type { StructureKind } from "../content/data.ts";
import type { MatchContext } from "../context.ts";
import { TIER } from "../context.ts";
import type { DamageInstance, Entity, World } from "../types.ts";
import { TEAM_NEUTRAL, WINNER_DRAW, WINNER_NONE } from "../types.ts";
import { getEntity, seenByTeam } from "../world/entity.ts";
import { grantCredits } from "./economy.ts";
import { emitPrivate, emitPublic, emitSeen, emitStructureChange } from "./events.ts";
import { noteNeutralDeath } from "./jungle.ts";
import { dropBuffs, wreckerTaken } from "./objectives.ts";
import { clearOrder } from "./orders.ts";
import { respawnDelay } from "./respawn.ts";
import { noteLastHit, noteTakedown } from "../programs/charges.ts";
import { run } from "../programs/api.ts";
import { childCtx } from "../programs/types.ts";
import { fireOnDeath, fireOnKill, ownerDied, unitDied } from "../programs/runtime.ts";

export function resolveDeaths(ctx: MatchContext, world: World): void {
  const dying = world.dying;
  if (dying.length === 0) return;
  dying.sort((a, b) => a.id - b.id);
  for (let i = 0; i < dying.length; i++) {
    const e = dying[i];
    const killer = e.killer as DamageInstance;
    emitSeen(world, "death", e);
    if (e.kind === "drone") droneDied(ctx, world, e, killer);
    else if (e.kind === "operative") operativeDied(ctx, world, e, killer);
    else if (e.kind === "structure") structureDied(ctx, world, e, killer);
    else if (e.kind === "neutral") neutralDied(ctx, world, e, killer);
    else if (e.kind === "sensor" || e.kind === "zone") {
      // A Sensor, ward, or destructible wall/trap that was broken is gone; it pays nothing.
      e.alive = false;
      e.removed = true;
    }
  }
  dying.length = 0;
  checkWinner(world);
}

/**
 * Private feedback for the player who dealt the killing blow on a Drone or neutral (added in the M2/M3 merge):
 * which unit, whether it was a deny, and the Credits it paid that player. The unit's handle is given only if the
 * player's team sees it as it dies, like the death event itself.
 */
function emitLastHit(world: World, seat: number, e: Entity, denied: boolean, amount: number): void {
  const credits = Math.floor(amount);
  const team = world.players[seat].team;
  emitPrivate(world, seat, {
    type: "lastHit",
    tick: world.tick,
    target: seenByTeam(e, team) ? e.alias[team] : null,
    kind: e.kind === "neutral" ? "neutral" : "drone",
    subtype: e.subtype,
    denied,
    credits,
  });
}

function droneDied(ctx: MatchContext, world: World, e: Entity, killer: DamageInstance): void {
  e.alive = false;
  e.removed = true;
  const rt = { ctx, world };
  if (e.obj !== null && e.obj.type === "summon" && (e.obj.role === "decoy" || e.obj.role === "clone")) {
    const node = e.obj.exec.prog.nodes[e.obj.node];
    const c = childCtx(e.obj.c);
    c.x = e.x;
    c.y = e.y;
    c.targetId = 0;
    run(rt, e.obj.exec, node, "onDeath", c);
  }
  unitDied(rt, e);
  if (e.isSummon) {
    if (killer.attackerSeat >= 0 && killer.attackerTeam !== e.team) noteLastHit(rt, killer.attackerSeat, "summon");
    return;
  }
  if (killer.attackerSeat < 0) return;
  const player = world.players[killer.attackerSeat];
  noteLastHit({ ctx, world }, player.seat, killer.attackerTeam !== e.team ? "enemyDrone" : "ownDrone");
  if (killer.attackerTeam !== e.team) {
    fireOnKill({ ctx, world }, player.seat, "last_hit", e);
    player.lastHits++;
    grantCredits(world, player.seat, e.reward, "lastHit");
    emitLastHit(world, player.seat, e, false, e.reward);
    world.events.push({
      type: "lastHit",
      tick: world.tick,
      seat: player.seat,
      entityId: e.id,
      subtype: e.subtype,
      denied: false,
      credits: e.reward,
    });
    return;
  }
  // Deny: the Drone's own team finished it. Decision: the reduced share goes to the nearest living enemy
  // Operative within the reward range; if none is there, nobody is paid.
  player.denies++;
  const share = Math.round(e.reward * ctx.rules.credits.denyShare);
  const range2 = ctx.rules.credits.denyRange * ctx.rules.credits.denyRange;
  let best: Entity | undefined;
  let bestD = 0;
  for (const p of world.players) {
    if (p.team === e.team) continue;
    const o = getEntity(world, p.entityId) as Entity;
    if (!o.alive) continue;
    const dx = o.x - e.x;
    const dy = o.y - e.y;
    const d2 = dx * dx + dy * dy;
    if (d2 > range2) continue;
    if (!best || d2 < bestD) {
      best = o;
      bestD = d2;
    }
  }
  if (best) grantCredits(world, best.seat, share, "deniedDrone");
  // The denier learns that the deny counted, not whether an enemy was near enough to be paid.
  emitLastHit(world, player.seat, e, true, 0);
  world.events.push({
    type: "lastHit",
    tick: world.tick,
    seat: player.seat,
    entityId: e.id,
    subtype: e.subtype,
    denied: true,
    credits: best ? share : 0,
  });
}

function operativeDied(ctx: MatchContext, world: World, e: Entity, killer: DamageInstance): void {
  const victim = world.players[e.seat];
  const window = ctx.rules.credits.assistWindow;
  victim.deaths++;
  // The kill belongs to the player who dealt the killing blow. If a Drone, structure or neutral dealt it, it goes
  // to the enemy player who damaged the victim most recently within the assist window (lowest seat on a tie).
  let killerSeat = killer.attackerSeat >= 0 && killer.attackerTeam !== e.team ? killer.attackerSeat : -1;
  if (killerSeat < 0) {
    let latest = -1;
    for (let s = 0; s < victim.damagedAt.length; s++) {
      const at = victim.damagedAt[s];
      if (at >= 0 && world.tick - at <= window && at > latest) {
        latest = at;
        killerSeat = s;
      }
    }
  }
  const assistSeats: number[] = [];
  for (let s = 0; s < victim.damagedAt.length; s++) {
    const at = victim.damagedAt[s];
    if (s !== killerSeat && at >= 0 && world.tick - at <= window) assistSeats.push(s);
    victim.damagedAt[s] = -1;
  }
  const rt = { ctx, world };
  if (killerSeat >= 0) {
    world.players[killerSeat].kills++;
    grantCredits(world, killerSeat, ctx.rules.credits.kill, "kill");
    for (const s of assistSeats) {
      world.players[s].assists++;
      grantCredits(world, s, ctx.rules.credits.assistShared / assistSeats.length, "assist");
    }
    // Recharge sources and on-kill Daemons: killing blow is a kill + last hit; kill and assists are takedowns.
    if (killer.attackerSeat === killerSeat) {
      noteLastHit(rt, killerSeat, "enemyOperative");
      fireOnKill(rt, killerSeat, "last_hit", e);
    }
    fireOnKill(rt, killerSeat, "kill", e);
    fireOnKill(rt, killerSeat, "takedown", e);
    noteTakedown(rt, killerSeat);
    for (const s of assistSeats) {
      noteTakedown(rt, s);
      fireOnKill(rt, s, "takedown", e);
    }
  }
  fireOnDeath(rt, victim, e);
  e.alive = false;
  e.hp = 0;
  // Buffs fall where their holder died, before its Programs and statuses end (M5).
  dropBuffs(rt, victim, e);
  ownerDied(rt, victim, e);
  clearOrder(e);
  e.hold = false;
  e.aggroId = 0;
  e.respawnTick = world.tick + respawnDelay(ctx.rules, world.tick);
  world.events.push({
    type: "kill",
    tick: world.tick,
    victimSeat: victim.seat,
    killerSeat,
    assistSeats,
    source: killer.sourceKind,
  });
  // Decision: the kill feed is public, as on a scoreboard. It names seats, never positions.
  emitPublic(world, { type: "kill", tick: world.tick, victimSeat: victim.seat, killerSeat, assistSeats });
}

function structureDied(ctx: MatchContext, world: World, e: Entity, killer: DamageInstance): void {
  const kind = e.subtype as StructureKind;
  e.alive = false;
  e.hp = 0;
  e.vulnerable = false;
  e.targetId = 0;
  e.aggroId = 0;
  e.killer = null;
  const isGate = e.tier === TIER.gate;
  if (isGate) e.restoreTick = world.tick + ctx.rules.gate.downTicks;
  // Structure rewards go to every member of the other team, whoever dealt the last hit.
  const credits = ctx.rules.structures[kind].credits;
  for (const p of world.players) {
    if (p.team !== e.team) grantCredits(world, p.seat, credits, "structure");
  }
  const change = isGate ? "down" : "destroyed";
  world.events.push({
    type: "structure",
    tick: world.tick,
    structureId: e.id,
    mapId: ctx.map.structures[world.structures.indexOf(e)].id,
    change,
    byTeam: killer.attackerTeam,
  });
  emitStructureChange(world, e, change);
}

function neutralDied(ctx: MatchContext, world: World, e: Entity, killer: DamageInstance): void {
  e.alive = false;
  e.team = TEAM_NEUTRAL;
  e.hp = 0;
  e.targetId = 0;
  e.killer = null;
  e.path = [];
  e.pathIdx = 0;
  unitDied({ ctx, world }, e);
  if (e.id === world.wrecker.entityId) {
    // The Wrecker is no camp: its take pays the whole team and sends the mech (objectives.ts).
    if (killer.attackerSeat >= 0) {
      noteLastHit({ ctx, world }, killer.attackerSeat, "neutral");
      fireOnKill({ ctx, world }, killer.attackerSeat, "last_hit", e);
    }
    wreckerTaken(ctx, world, e, killer);
    return;
  }
  if (killer.attackerSeat >= 0) {
    world.players[killer.attackerSeat].campKills++;
    grantCredits(world, killer.attackerSeat, e.reward, "camp");
    emitLastHit(world, killer.attackerSeat, e, false, e.reward);
    noteLastHit({ ctx, world }, killer.attackerSeat, "neutral");
    fireOnKill({ ctx, world }, killer.attackerSeat, "last_hit", e);
  }
  noteNeutralDeath(ctx, world, e, killer.attackerSeat);
}

/** A destroyed Core ends the match at once. Both Cores falling in the same tick is a draw. */
function checkWinner(world: World): void {
  if (world.winner !== WINNER_NONE) return;
  let lostA = false;
  let lostB = false;
  for (const s of world.structures) {
    if (s.tier === TIER.core && !s.alive) {
      if (s.team === 0) lostA = true;
      else lostB = true;
    }
  }
  if (!lostA && !lostB) return;
  world.winner = lostA && lostB ? WINNER_DRAW : lostA ? 1 : 0;
  world.endTick = world.tick;
  world.events.push({ type: "matchEnd", tick: world.tick, winner: world.winner });
  emitPublic(world, {
    type: "matchEnd",
    tick: world.tick,
    winner: world.winner === WINNER_DRAW ? "draw" : world.winner === 0 ? "A" : "B",
  });
}
