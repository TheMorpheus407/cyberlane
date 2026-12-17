// Entity construction and bookkeeping (ids, aliases, removal).
import type { UnitRules } from "../content/rules.ts";
import type { SummonObject } from "../programs/runtimeTypes.ts";
import type { Entity, EntityKind, Team, World } from "../types.ts";
import { ORDER_NONE } from "../types.ts";

function blankEntity(id: number, kind: EntityKind, subtype: string, team: Team, x: number, y: number): Entity {
  return {
    id,
    kind,
    subtype,
    team,
    x,
    y,
    radius: 0,
    alive: true,
    removed: false,
    alias: [0, 0],
    disguiseAlias: [0, 0],
    seenBy: team === 0 ? 1 : team === 1 ? 2 : 0,
    coverId: -1,
    hp: 0,
    maxHp: 0,
    regen: 0,
    plating: 0,
    firewall: 0,
    resilience: 0,
    vulnerable: true,
    inert: false,
    speed: 0,
    path: [],
    pathIdx: 0,
    goalX: x,
    goalY: y,
    stuck: 0,
    prevX: x,
    prevY: y,
    pushX: 0,
    pushY: 0,
    facingX: team === 1 ? -1 : 1,
    facingY: 0,
    atkDamage: 0,
    atkType: "kinetic",
    atkRange: 0,
    atkCooldown: 0,
    atkReadyTick: 0,
    swingTarget: 0,
    projSpeed: 0,
    targetId: 0,
    vision: 0,
    thinkTick: 0,
    seat: -1,
    order: ORDER_NONE,
    allowOwn: false,
    keepAttacking: false,
    amActive: false,
    amX: x,
    amY: y,
    hold: false,
    selfTarget: false,
    guardPlaced: false,
    guardX: x,
    guardY: y,
    guardTick: 0,
    orderSeq: -1,
    castSeq: -1,
    respawnTick: -1,
    chaseTick: 0,
    chaseX: x,
    chaseY: y,
    lane: -1,
    routeIdx: 0,
    prefersStructures: false,
    reward: 0,
    tier: -1,
    restoreTick: -1,
    aggroId: 0,
    aggroUntil: 0,
    campId: -1,
    homeX: x,
    homeY: y,
    srcId: 0,
    payload: null,
    expireTick: -1,
    buffUntil: 0,
    originTeam: -1,
    killer: null,
    baseSpeed: 0,
    baseAtkDamage: 0,
    baseAps: 0,
    basePlating: 0,
    baseFirewall: 0,
    baseRegen: 0,
    baseCompute: 0,
    compute: 0,
    bw: 0,
    bwMax: 0,
    bwRegen: 0,
    en: 0,
    enMax: 0,
    enRegen: 0,
    cc: 0,
    prot: 0,
    dmgRedPct: 0,
    dmgRedFlat: 0,
    hpFloor: 0,
    healCut: 0,
    stealth: 0,
    stealthRadius: 0,
    trueSight: 0,
    disguise: "",
    isSummon: false,
    terrainPass: false,
    uptime: {},
    history: [],
    shield: 0,
    statusCount: 0,
    revealed: 0,
    exposedUntil: -1,
    detects: false,
    resBoost: 0,
    rechargeBoost: 0,
    lifestealAtk: 0,
    lifestealProg: 0,
    lifestealDaemon: 0,
    lifestealDot: 0,
    baseLifesteal: 0,
    critChance: 0,
    critAcc: 0,
    kineticPen: 0,
    techPen: 0,
    healPower: 0,
    baseRechargeHaste: 0,
    busyUntil: 0,
    dispTicks: 0,
    dispVX: 0,
    dispVY: 0,
    dispKind: 0,
    walked: 0,
    hurtTick: -1,
    stillSince: 0,
    sortieUntil: 0,
    aliveSince: 0,
    coverSince: 0,
    obj: null,
  };
}

export function applyUnitRules(e: Entity, u: UnitRules): void {
  e.radius = u.radius;
  e.maxHp = u.maxHp;
  e.hp = u.maxHp;
  e.regen = u.regen;
  e.plating = u.plating;
  e.firewall = u.firewall;
  e.speed = u.speed;
  e.vision = u.vision;
  e.atkDamage = u.attack.damage;
  e.atkType = u.attack.type;
  e.atkRange = u.attack.range;
  e.atkCooldown = u.attack.cooldown;
  e.projSpeed = u.attack.projSpeed;
  e.baseSpeed = u.speed;
  e.baseAtkDamage = u.attack.damage;
  e.baseAps = u.attack.aps;
  e.basePlating = u.plating;
  e.baseFirewall = u.firewall;
  e.baseRegen = u.regen;
}

/** Creates an entity with the next id and appends it; ids therefore follow creation order. */
export function addEntity(world: World, kind: EntityKind, subtype: string, team: Team, x: number, y: number, publiclyKnown = false): Entity {
  const e = blankEntity(world.nextId++, kind, subtype, team, x, y);
  world.entities.push(e);
  world.byId.set(e.id, e);
  // A team always knows its own entities. What is public knowledge (map and roster) is known to both at once.
  if (publiclyKnown || team === 0) grantAlias(world, e, 0);
  if (publiclyKnown || team === 1) grantAlias(world, e, 1);
  return e;
}

/** Gives the entity a handle in a team's views. Handles count only what that team has seen. */
export function grantAlias(world: World, e: Entity, team: 0 | 1): number {
  if (e.alias[team] === 0) {
    const t = world.teams[team];
    const alias = t.nextAlias++;
    e.alias[team] = alias;
    t.entityOfAlias.set(alias, e.id);
  }
  return e.alias[team];
}

/** Gives a disguised unit a fresh enemy-only Drone alias so its true Operative handle is never leaked. */
export function grantDisguiseAlias(world: World, e: Entity, team: 0 | 1): number {
  if (e.disguiseAlias[team] === 0) {
    const t = world.teams[team];
    const alias = t.nextAlias++;
    e.disguiseAlias[team] = alias;
    t.entityOfAlias.set(alias, e.id);
  }
  return e.disguiseAlias[team];
}

/** Removes any active disguise aliases when vis.disguise ends or breaks. */
export function clearDisguiseAliases(world: World, e: Entity): void {
  if (e.disguiseAlias[0] !== 0) {
    world.teams[0].entityOfAlias.delete(e.disguiseAlias[0]);
    e.disguiseAlias[0] = 0;
  }
  if (e.disguiseAlias[1] !== 0) {
    world.teams[1].entityOfAlias.delete(e.disguiseAlias[1]);
    e.disguiseAlias[1] = 0;
  }
}

/** True when `e` is currently disguised as an allied Drone from `team`'s point of view (and not revealed). */
export function isDisguisedFrom(e: Entity, team: number): boolean {
  return e.team !== team && e.disguise !== "" && (e.revealed & (1 << team)) === 0;
}

/** Handle under which `team` sees `e` right now (disguise alias while hidden as a Drone, otherwise real alias). */
export function displayAlias(e: Entity, team: 0 | 1): number {
  if (isDisguisedFrom(e, team) && e.disguiseAlias[team] !== 0) {
    return e.disguiseAlias[team];
  }
  return e.alias[team];
}

/** Resolves a client-supplied handle for `team`, refusing true-alias probes against an unrevealed disguised enemy. */
export function resolveAlias(world: World, team: 0 | 1, alias: number): Entity | undefined {
  const id = world.teams[team].entityOfAlias.get(alias);
  if (id === undefined) return undefined;
  const e = getEntity(world, id);
  if (!e || e.removed) return undefined;
  if (isDisguisedFrom(e, team) && e.disguiseAlias[team] !== 0 && alias !== e.disguiseAlias[team]) {
    return undefined;
  }
  return e;
}

function pruneLive(list: Entity[]): void {
  if (list.length === 0) return;
  let w = 0;
  for (let r = 0; r < list.length; r++) {
    const e = list[r];
    if (!e.removed && e.alive) list[w++] = e;
  }
  list.length = w;
}

/**
 * Snapshots owner appearance onto a newly spawned `wld.decoy` or `wld.clone` so enemy views never live-read
 * an unseen owner's state from fog, and swaps the enemy-team alias (always from fog, 50/50 PRNG when in sight)
 * so scripts cannot filter illusions via `e.id !== view.players[seat].entityId`.
 */
export function setupIllusion(world: World, owner: Entity, illusion: Entity, obj: SummonObject): void {
  if (owner.kind !== "operative" || owner.seat < 0) return;
  const player = world.players[owner.seat];
  const buffs: { name: string; until: number }[] = [];
  if (player) {
    for (let i = 0; i < player.buffs.length; i++) {
      const b = player.buffs[i];
      if (b.until > world.tick) buffs.push({ name: b.name, until: b.until });
    }
  }
  obj.illusion = {
    seat: owner.seat,
    maxHp: owner.maxHp,
    hpFrac: Math.max(0.01, Math.min(1, owner.hp / Math.max(1, owner.maxHp))),
    radius: owner.radius,
    buffs,
  };
  const opp: 0 | 1 = owner.team === 0 ? 1 : 0;
  grantAlias(world, illusion, opp);
  const coin = (((world.seed * 2654435761) ^ (world.tick * 40503) ^ (illusion.id * 12289)) >>> 15) & 1;
  const swap = !seenByTeam(owner, opp) || coin === 1;
  if (swap && owner.alias[opp] !== 0 && illusion.alias[opp] !== 0) {
    const aOwner = owner.alias[opp];
    const aIll = illusion.alias[opp];
    owner.alias[opp] = aIll;
    illusion.alias[opp] = aOwner;
    world.teams[opp].entityOfAlias.set(aIll, owner.id);
    world.teams[opp].entityOfAlias.set(aOwner, illusion.id);
  }
}

/** Drops entities marked as removed, keeping id order, and resyncs roster aliases once a player's illusions end. */
export function sweepRemoved(world: World): void {
  const list = world.entities;
  let w = 0;
  let sweptIllusion = false;
  for (let r = 0; r < list.length; r++) {
    const e = list[r];
    if (e.removed) {
      if (e.kind === "drone" && (e.subtype === "decoy" || e.subtype === "clone")) sweptIllusion = true;
      world.byId.delete(e.id);
      if (e.alias[0] !== 0) world.teams[0].entityOfAlias.delete(e.alias[0]);
      if (e.alias[1] !== 0) world.teams[1].entityOfAlias.delete(e.alias[1]);
      if (e.disguiseAlias[0] !== 0) world.teams[0].entityOfAlias.delete(e.disguiseAlias[0]);
      if (e.disguiseAlias[1] !== 0) world.teams[1].entityOfAlias.delete(e.disguiseAlias[1]);
    } else {
      list[w++] = e;
    }
  }
  list.length = w;
  if (sweptIllusion) {
    for (let i = 0; i < world.players.length; i++) {
      const p = world.players[i];
      let hasLive = false;
      for (let k = 0; k < list.length; k++) {
        const u = list[k];
        if (u.alive && !u.removed && u.kind === "drone" && (u.subtype === "decoy" || u.subtype === "clone") && u.srcId === p.entityId) {
          hasLive = true;
          break;
        }
      }
      if (!hasLive) {
        const owner = getEntity(world, p.entityId);
        if (owner) {
          p.rosterAlias[0] = owner.alias[0];
          p.rosterAlias[1] = owner.alias[1];
        }
      }
    }
  }
  pruneLive(world.barriers);
  pruneLive(world.tempWalls);
  pruneLive(world.smokes);
  pruneLive(world.brushes);
}

export function getEntity(world: World, id: number): Entity | undefined {
  return id === 0 ? undefined : world.byId.get(id);
}

export function distSq(a: Entity, b: Entity): number {
  const dx = a.x - b.x;
  const dy = a.y - b.y;
  return dx * dx + dy * dy;
}

/** Attack range is measured from the attacker's regulation centre (plus any grown chassis hull) to the target's edge. */
export function inAttackRange(a: Entity, target: Entity): boolean {
  const selfExtra = a.kind === "operative" && a.radius > 0.5 ? a.radius - 0.5 : 0;
  const reach = a.atkRange + selfExtra + target.radius;
  return distSq(a, target) <= reach * reach;
}

/** True if `team` currently sees the entity. */
export function seenByTeam(e: Entity, team: number): boolean {
  return (e.seenBy & (1 << team)) !== 0;
}
