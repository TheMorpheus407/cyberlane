// The only way out of the rules core for bots and clients: the snapshot and the events a team or a player may
// perceive. Everything here is freshly built plain data; entity ids are the viewing team's aliases, so that no
// number in a view depends on something the team has not seen.
import type { MatchContext } from "../context.ts";
import { teamName } from "../context.ts";
import type { ViewEvent } from "../systems/events.ts";
import { inOwnBase } from "../systems/respawn.ts";
import { canShop, programSellLockUntil } from "../systems/transaction.ts";
import type { Entity, Player, World } from "../types.ts";
import { CC_ROOT, ORDER_ATTACK, ORDER_MOVE, WINNER_DRAW, WINNER_NONE } from "../types.ts";
import { getEntity, seenByTeam } from "../world/entity.ts";
import { hiddenFromEnemies } from "../systems/vision.ts";
import { buffsOf, castingOf, effectsOf, entityView, isDisabled, visibleAlias, visionOf, zoneView } from "./entityView.ts";
import type {
  BuildView,
  EntityView,
  ObjectiveView,
  PlayerInfo,
  PlayerView,
  ProgramStateView,
  SelfView,
  StructureView,
  TeamView,
  ZoneView,
} from "./types.ts";

export type {
  BuffView,
  BuildView,
  CastingView,
  EffectView,
  EntityView,
  ObjectiveView,
  PlayerInfo,
  PlayerView,
  ProgramStateView,
  SelfView,
  StructureView,
  TeamView,
  ViewTeam,
  ZoneView,
} from "./types.ts";

function copyEvent(ev: ViewEvent): ViewEvent {
  if (ev.type === "kill") return { ...ev, assistSeats: ev.assistSeats.slice() };
  if (ev.type === "quote") return { ...ev, errors: ev.errors.slice() };
  if (ev.type === "rejected" && ev.errors) return { ...ev, errors: ev.errors.slice() };
  if (ev.type === "attack" && ev.extraTargets) return { ...ev, extraTargets: ev.extraTargets.slice() };
  if (ev.type === "attackArc") return { ...ev, targets: ev.targets.slice() };
  return { ...ev };
}

function buildView(p: Player): BuildView {
  // Definitions are frozen when they are compiled; the list is new for every view.
  return { augments: { ...p.build.augments }, programs: p.build.programs.slice() };
}

function programStates(ctx: MatchContext, world: World, p: Player, own = false): ProgramStateView[] {
  const copy = own && p.copy && world.tick < p.copy.until ? p.copy.state : undefined;
  const casting = own ? p.casting?.ps ?? p.channel?.ps : undefined;
  const locks = own && ctx.rules.credits.usedProgramLockTicks > 0 ? programSellLockUntil(world, p.seat) : null;
  return p.programs.map((equipped) => {
    const borrowed = copy?.prog.id === equipped.prog.id ? copy : casting?.granted && casting.prog.id === equipped.prog.id ? casting : undefined;
    const ps = borrowed ?? equipped;
    const pending = ps.stage > 0 && world.tick < ps.recastUntil;
    return {
      id: ps.prog.id,
      charges: ps.charges,
      maxCharges: ps.prog.maxCharges,
      fill: ps.fill,
      stage: pending ? ps.stage : 0,
      stageTicksLeft: pending ? ps.recastUntil - world.tick : 0,
      on: ps.prog.kind === "toggle" && ps.live !== null,
      ...(own ? { borrowed: borrowed?.prog.def ?? null, sellLockedUntil: locks?.get(equipped.prog.id) ?? 0 } : {}),
    };
  });
}

function objectiveViews(ctx: MatchContext, world: World, team: 0 | 1): ObjectiveView[] {
  const out: ObjectiveView[] = [];
  for (const o of ctx.map.objectives) {
    const relay = o.type === "relay";
    const id = relay ? world.relay.entityId : o.type === "wrecker" ? world.wrecker.entityId : 0;
    const e = getEntity(world, id);
    if (!e) continue;
    const visible = seenByTeam(e, team);
    if (relay) {
      const s = world.relay;
      const rules = ctx.rules.relay;
      const capturing = visible && s.capTeam >= 0;
      out.push({
        id: o.id,
        type: "relay",
        x: e.x,
        y: e.y,
        radius: e.radius,
        entityId: e.alias[team],
        visible,
        up: rules.on && world.tick >= rules.first,
        owner: s.owner < 0 ? null : teamName(s.owner),
        lockedUntilTick: world.tick < s.lockedUntil ? s.lockedUntil : null,
        captureRadius: rules.captureRadius,
        capturingTeam: capturing ? teamName(s.capTeam) : null,
        captureProgress: capturing ? s.capTicks / rules.captureTicks : visible ? 0 : null,
        respawnTick: null,
        lane: null,
      });
    } else {
      const s = world.wrecker;
      out.push({
        id: o.id,
        type: "wrecker",
        x: e.homeX,
        y: e.homeY,
        radius: e.radius,
        entityId: e.alias[team],
        visible,
        up: ctx.rules.wrecker.on && s.respawnTick < 0,
        owner: s.takenBy < 0 ? null : teamName(s.takenBy),
        lockedUntilTick: null,
        captureRadius: 0,
        capturingTeam: null,
        captureProgress: null,
        respawnTick: s.respawnTick >= 0 ? s.respawnTick : null,
        lane: s.lane >= 0 ? ctx.laneIds[s.lane] : null,
      });
    }
  }
  return out;
}

function structureView(ctx: MatchContext, world: World, team: 0 | 1, s: Entity, index: number): StructureView {
  const def = ctx.map.structures[index];
  const visible = seenByTeam(s, team);
  return {
    id: s.alias[team],
    mapId: def.id,
    team: teamName(s.team),
    kind: s.subtype,
    lane: def.lane,
    x: s.x,
    y: s.y,
    radius: s.radius,
    attackRange: s.atkRange,
    status: s.alive ? "up" : s.restoreTick >= 0 ? "down" : "destroyed",
    vulnerable: s.vulnerable,
    backOnlineTick: !s.alive && s.restoreTick >= 0 ? s.restoreTick : null,
    visible,
    integrity: visible ? s.hp : null,
    maxIntegrity: s.maxHp,
    targetId: visible && s.targetId !== 0 ? visibleAlias(world, team, s.targetId) : null,
    vision: s.team === team ? visionOf(s) : 0,
  };
}

/** The filtered snapshot and events for one team. */
export function buildTeamView(ctx: MatchContext, world: World, team: 0 | 1): TeamView {
  const entities: EntityView[] = [];
  const zones: ZoneView[] = [];
  for (const e of world.entities) {
    if (e.kind === "structure" || !e.alive || e.removed || !seenByTeam(e, team)) continue;
    if (e.kind === "zone") {
      const z = zoneView(world, team, e);
      if (z) zones.push(z);
      continue;
    }
    entities.push(entityView(ctx, world, team, e));
  }
  const players: PlayerInfo[] = world.players.map((p) => {
    const ally = p.team === team;
    const e = getEntity(world, p.entityId) as Entity;
    return {
      seat: p.seat,
      team: teamName(p.team),
      entityId: ally ? e.alias[team] : p.rosterAlias[team],
      kills: p.kills,
      deaths: p.deaths,
      assists: p.assists,
      build: buildView(p),
      credits: ally ? p.credits : null,
      lastHits: ally ? p.lastHits : null,
      alive: ally ? e.alive : null,
      respawnTick: ally && !e.alive ? e.respawnTick : null,
      buildPrice: p.price,
      programs: ally ? programStates(ctx, world, p) : null,
    };
  });
  return {
    tick: world.tick,
    window: Math.floor(world.tick / ctx.windowTicks),
    timeSeconds: world.tick / ctx.rules.tickRate,
    team: teamName(team),
    winner: world.winner === WINNER_NONE ? null : world.winner === WINNER_DRAW ? "draw" : teamName(world.winner),
    players,
    entities,
    structures: world.structures.map((s, i) => structureView(ctx, world, team, s, i)),
    events: world.teamEvents[team].map(copyEvent),
    zones,
    objectives: objectiveViews(ctx, world, team),
  };
}

/** The filtered snapshot and events for one player: the team view plus the own Operative in full. */
export function buildPlayerView(ctx: MatchContext, world: World, seat: number): PlayerView {
  const player = world.players[seat];
  if (!player) throw new Error(`no seat ${seat}`);
  const team = player.team;
  const e = getEntity(world, player.entityId) as Entity;
  const view = buildTeamView(ctx, world, team);
  const events = view.events.concat(world.seatEvents[seat].map(copyEvent));
  // Team events and private events are each in tick order; a stable sort merges them.
  events.sort((a, b) => a.tick - b.tick);
  const self: SelfView = {
    id: e.alias[team],
    seat,
    team: teamName(team),
    x: e.x,
    y: e.y,
    radius: e.radius,
    alive: e.alive,
    integrity: e.hp,
    maxIntegrity: e.maxHp,
    credits: player.credits,
    build: buildView(player),
    attackDamage: e.atkDamage,
    attackRange: e.atkRange,
    attackCooldown: e.atkCooldown,
    attackReadyIn: Math.max(0, e.atkReadyTick - world.tick),
    moveSpeed: e.speed * ctx.rules.tickRate,
    visionRange: e.vision,
    plating: e.plating,
    firewall: e.firewall,
    inBase: e.alive && inOwnBase(ctx, e),
    inCover: e.alive && e.coverId !== -1,
    hidden: hiddenFromEnemies(world, e),
    canShop: canShop(ctx, world, player),
    respawnIn: e.alive ? 0 : Math.max(0, e.respawnTick - world.tick),
    order: e.order === ORDER_ATTACK ? "attack" : e.order === ORDER_MOVE ? "move" : "none",
    targetId: e.targetId === 0 ? null : visibleAlias(world, team, e.targetId),
    moving: e.pathIdx < e.path.length,
    bandwidth: e.bw,
    maxBandwidth: e.bwMax,
    energy: e.en,
    maxEnergy: e.enMax,
    compute: e.compute,
    shield: e.shield,
    effects: effectsOf(world, e, team),
    disabled: isDisabled(e),
    rooted: (e.cc & CC_ROOT) !== 0,
    casting: castingOf(world, e),
    programs: programStates(ctx, world, player, true),
    revision: player.revision,
    buildPrice: player.price,
    route: e.alive ? e.path.slice(e.pathIdx) : [],
    attackMove: e.alive && e.amActive ? { x: e.amX, y: e.amY } : null,
    buffs: buffsOf(world, e),
    regen: e.regen * ctx.rules.tickRate,
    bandwidthRegen: e.bwRegen * (1 + e.resBoost) * ctx.rules.tickRate,
    energyRegen: e.enRegen * (1 + e.resBoost) * ctx.rules.tickRate,
    projectileSpeed: e.projSpeed * ctx.rules.tickRate,
    resilience: e.resilience,
    critChance: e.critChance * 100,
    lifesteal: Math.max(e.baseLifesteal, e.lifestealAtk) * 100,
    kineticPen: e.kineticPen * 100,
    techPen: e.techPen * 100,
    healPower: e.healPower * 100,
    rechargeHaste: e.rechargeBoost * 100,
  };
  return { ...view, events, seat, self };
}
