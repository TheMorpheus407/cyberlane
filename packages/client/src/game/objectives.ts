// Camps, buffs, pickups, Sensors, the Relay, the Wrecker and its mech as the view shows them, in one shape the
// drawing, the HUD, the minimap and the sounds read (pure, tested in test/objectives.test.ts against views of the
// real core). Everything here comes from the team's own view and from published numbers (the balance the match
// started with); nothing is guessed about what the team does not see:
// - pickups: entities of kind `pickup` (`subtype` the buff, `expiresIn`, `buffs[0].ticksLeft` the time it gives);
//   a pickup that gives less than the buff's full length is the buff of a holder who died (its clock runs on);
// - buffs on Operatives: `buffs` of every seen Operative (`self.buffs` for the own one);
// - Sensors: entities of kind `sensor` (`sourceId` the holder when seen, `detects` on own Sensors);
// - the Relay and the Wrecker: `view.objectives` (public: holder, lock, up, return tick, last take and lane; by
//   sight only: a capture in progress), the Wrecker's Integrity and target from its entity while it is seen;
// - the mech: a Drone of subtype `wrecker`;
// - camps: the view says nothing about camps beyond the neutrals the team sees, so their state is inferred: members
//   in sight (up, fighting), the camp's place in sight and empty (cleared, waiting for its first spawn), a fresh
//   pickup of the camp's buff lying at its post (cleared when the pickup fell), out of sight (the last state seen).
import type { EntityView, MapData, PlayerView, TeamName, ViewEvent } from "@cyberlane/protocol";
import type { BuffView } from "@cyberlane/sim";

export const BUFFS = ["ESCORT", "BITE", "OVERCLOCK"] as const;

/** What the adapter needs from the balance the match runs with (all public). */
export interface ObjectiveRules {
  tickRate: number;
  /** Ticks after the start until camps first appear. */
  firstSpawnTicks: number;
  /** Ticks after clearing until a camp returns, per camp type (default for the rest). */
  respawnTicks: number;
  respawnByType?: Record<string, number>;
  /** Ticks a camp's fresh pickup lies on the ground. */
  pickupTicks?: number;
  /** Full length of each buff in ticks. */
  buffTicks?: Record<string, number>;
  /** Tick from which the Relay can be taken. */
  relayFirstTick?: number;
  relayLockTicks?: number;
  relayCaptureTicks?: number;
  /** Credits per second every member of the holding team earns. */
  relayIncomePerSecond?: number;
  /** The Wrecker's leash around its pit, metres. */
  wreckerLeash?: number;
  wreckerRespawnTicks?: number;
  /** OVERCLOCK's boosts from its definition: share added to resource regeneration and to recharges. */
  overclock?: { regen: number; recharge: number };
}

/** The amounts of `st.boost` blocks of a stat anywhere in a buff's Program definitions (0 if none). */
function boostOf(programs: unknown, stat: string): number {
  let sum = 0;
  const walk = (n: unknown): void => {
    if (Array.isArray(n)) {
      for (const x of n) walk(x);
      return;
    }
    if (n === null || typeof n !== "object") return;
    const o = n as Record<string, unknown>;
    if (o.block === "st.boost" && o.stat === stat && typeof o.amount === "number") sum += o.amount;
    for (const v of Object.values(o)) walk(v);
  };
  walk(programs);
  return sum;
}

/** Back-compatible name of the camp part of the rules. */
export type CampRules = ObjectiveRules | { firstSpawnTicks: number; respawnTicks: number };

/** The rules from a match's balance (the numbers are public: everybody plays with the same file). */
export function objectiveRules(balance: {
  tickRate: number;
  camps: { firstSpawnSeconds: number; respawnSeconds: number; pickupSeconds?: number; types: Record<string, { respawnSeconds?: number }> };
  buffs?: Record<string, { implemented?: boolean; durationSeconds: number; programs?: unknown }>;
  objectives: { relay?: { firstSeconds?: number; lockSeconds?: number; captureSeconds?: number; incomePerSecond?: number }; wrecker?: { leashRange?: number; respawnSeconds?: number } };
}): ObjectiveRules {
  const hz = balance.tickRate;
  const t = (s: number): number => Math.round(s * hz);
  const respawnByType: Record<string, number> = {};
  for (const [type, c] of Object.entries(balance.camps.types)) if (c.respawnSeconds !== undefined) respawnByType[type] = t(c.respawnSeconds);
  const buffTicks: Record<string, number> = {};
  for (const [name, b] of Object.entries(balance.buffs ?? {})) if (b.implemented !== false) buffTicks[name] = t(b.durationSeconds);
  const relay = balance.objectives.relay;
  const wrecker = balance.objectives.wrecker;
  return {
    tickRate: hz,
    firstSpawnTicks: t(balance.camps.firstSpawnSeconds),
    respawnTicks: t(balance.camps.respawnSeconds),
    respawnByType,
    pickupTicks: t(balance.camps.pickupSeconds ?? 30),
    buffTicks,
    relayFirstTick: relay?.firstSeconds !== undefined ? t(relay.firstSeconds) : undefined,
    relayLockTicks: relay?.lockSeconds !== undefined ? t(relay.lockSeconds) : undefined,
    relayCaptureTicks: relay?.captureSeconds !== undefined ? Math.max(1, t(relay.captureSeconds)) : undefined,
    relayIncomePerSecond: relay?.incomePerSecond,
    wreckerLeash: wrecker?.leashRange,
    wreckerRespawnTicks: wrecker?.respawnSeconds !== undefined ? t(wrecker.respawnSeconds) : undefined,
    overclock: balance.buffs?.OVERCLOCK ? { regen: boostOf(balance.buffs.OVERCLOCK.programs, "resourceRegen"), recharge: boostOf(balance.buffs.OVERCLOCK.programs, "recharge") } : undefined,
  };
}

export interface PickupState {
  id: number;
  buff: string;
  x: number;
  y: number;
  /** Ticks until it disappears. */
  expiresIn: number;
  /** Ticks the buff would last on whoever collects it now. */
  gives: number;
  /** The buff of a holder who died (it gives what was left, and its clock runs on the ground). */
  dropped: boolean;
  /** Share of its time on the ground that is left, 0..1 (the countdown ring). */
  left: number;
}

export interface CarrierState {
  unitId: number;
  team: TeamName;
  buff: string;
  ticksLeft: number;
  /** Share of the buff's full length that is left, 0..1. */
  left: number;
}

export interface SensorState {
  id: number;
  team: TeamName;
  x: number;
  y: number;
  /** The Operative it circles, if the team sees it. */
  holderId: number | null;
  integrity: number;
  maxIntegrity: number;
  /** Own Sensors: sees into cover. */
  detects: boolean;
}

export interface RelayState {
  id: string;
  x: number;
  y: number;
  /** The mast's handle (public from the start). */
  entityId: number;
  visible: boolean;
  /** The rules are in force (its start time has passed). */
  up: boolean;
  /** Before its start: the tick it opens (published number), else null. */
  opensAt: number | null;
  owner: TeamName | null;
  /** Tick until which it cannot be taken, or null. */
  lockedUntil: number | null;
  captureRadius: number;
  /** Only while the team sees the mast: whose capture is in progress and how far (0..1). */
  capturing: TeamName | null;
  progress: number | null;
}

export interface WreckerState {
  id: string;
  x: number;
  y: number;
  entityId: number;
  visible: boolean;
  /** It stands in its pit (public). */
  up: boolean;
  /** Tick at which it stands in its pit again (public), null while it is up. */
  respawnTick: number | null;
  /** The team that took it last, and the lane of that mech (public). */
  lastTakenBy: TeamName | null;
  lane: string | null;
  leash: number;
  /** The machine while the team sees it: where it is, its Integrity, what it attacks. */
  seen: { x: number; y: number; integrity: number; maxIntegrity: number; targetId: number | null } | null;
}

export interface MechState {
  id: number;
  team: TeamName;
  x: number;
  y: number;
  lane: string | null;
  integrity: number;
  maxIntegrity: number;
}

/** The legacy shape of the objectives (kept for the smoke report). */
export interface ObjectiveState {
  id: string;
  type: string;
  x: number;
  y: number;
  entityId: number | null;
  owner: TeamName | null;
  lane: string | null;
}

export type CampPhase = "unknown" | "waiting" | "up" | "fighting" | "cleared";

export interface CampState {
  id: string;
  type: string;
  x: number;
  y: number;
  phase: CampPhase;
  /** Members in sight. */
  members: number;
  /** Tick at which a cleared camp returns, if known. */
  respawnTick: number | null;
}

export interface WorldState {
  tick: number;
  pickups: PickupState[];
  carriers: CarrierState[];
  /** The own Operative's buffs (from `self.buffs`, also while it is offline: then empty). */
  ownBuffs: CarrierState[];
  sensors: SensorState[];
  relay: RelayState | null;
  wrecker: WreckerState | null;
  mechs: MechState[];
  objectives: ObjectiveState[];
  camps: CampState[];
}

/** What the team last knew about each camp (the view forgets what it does not see). */
export class CampMemory {
  readonly last = new Map<string, { phase: CampPhase; respawnTick: number | null; seenMembersTick: number }>();
}

function campOf(map: MapData, e: EntityView): number {
  let best = -1;
  let bestD = 12;
  map.camps.forEach((c, i) => {
    if (c.type !== e.subtype) return;
    const d = Math.hypot(c.x - e.x, c.y - e.y);
    if (d < bestD) {
      bestD = d;
      best = i;
    }
  });
  return best;
}

function full(rules: CampRules, buff: string): number | undefined {
  return "buffTicks" in rules ? rules.buffTicks?.[buff] : undefined;
}

function isTeam(t: string): t is TeamName {
  return t === "A" || t === "B";
}

/** The buff a pickup gives, and whether it is a dropped one, from its view (pure). */
export function pickupOf(e: EntityView, rules: CampRules): PickupState {
  const gives = e.buffs[0]?.ticksLeft ?? 0;
  const length = full(rules, e.subtype);
  // A camp's fresh drop gives the full length; a dropped buff gives what was left, which shrinks while it lies.
  const dropped = length !== undefined ? gives < length : false;
  const lies = "pickupTicks" in rules && rules.pickupTicks ? rules.pickupTicks : 900;
  return { id: e.id, buff: e.subtype, x: e.x, y: e.y, expiresIn: e.expiresIn, gives, dropped, left: Math.max(0, Math.min(1, e.expiresIn / lies)) };
}

function carriersOf(unitId: number, team: TeamName, buffs: BuffView[], rules: CampRules): CarrierState[] {
  return buffs.map((b) => {
    const length = full(rules, b.name);
    return { unitId, team, buff: b.name, ticksLeft: b.ticksLeft, left: length ? Math.max(0, Math.min(1, b.ticksLeft / length)) : 1 };
  });
}

/**
 * The world state of a view. `sees(x, y)`: does the team see that point now (the drawn fog field)? `memory` carries
 * the camps' last known state from one view to the next.
 */
export function worldStateFromView(view: PlayerView, map: MapData, memory: CampMemory, rules: CampRules, sees: (x: number, y: number) => boolean): WorldState {
  const pickups: PickupState[] = [];
  const carriers: CarrierState[] = [];
  const sensors: SensorState[] = [];
  const mechs: MechState[] = [];
  const members = new Map<number, { n: number; fighting: boolean }>();
  const byId = new Map<number, EntityView>();
  for (const e of view.entities) byId.set(e.id, e);
  for (const e of view.entities) {
    if (e.kind === "pickup") {
      pickups.push(pickupOf(e, rules));
      continue;
    }
    if (e.kind === "operative" && isTeam(e.team) && e.buffs.length > 0) carriers.push(...carriersOf(e.id, e.team, e.buffs, rules));
    if (e.kind === "sensor" && isTeam(e.team)) {
      sensors.push({ id: e.id, team: e.team, x: e.x, y: e.y, holderId: e.sourceId, integrity: e.integrity, maxIntegrity: e.maxIntegrity, detects: e.detects });
      continue;
    }
    if (e.kind === "drone" && e.subtype === "wrecker" && isTeam(e.team)) {
      mechs.push({ id: e.id, team: e.team, x: e.x, y: e.y, lane: e.lane, integrity: e.integrity, maxIntegrity: e.maxIntegrity });
      continue;
    }
    if (e.kind !== "neutral" || e.subtype === "relay" || e.subtype === "wrecker") continue;
    const c = campOf(map, e);
    if (c < 0) continue;
    const m = members.get(c) ?? { n: 0, fighting: false };
    m.n++;
    if (e.targetId !== null) m.fighting = true;
    members.set(c, m);
  }
  const self = view.self;
  const ownBuffs = self ? carriersOf(self.id, self.team, self.buffs ?? [], rules) : [];

  // The Relay and the Wrecker: public state from `objectives`, the rest only while seen.
  let relay: RelayState | null = null;
  let wrecker: WreckerState | null = null;
  const objectives: ObjectiveState[] = [];
  for (const o of view.objectives ?? []) {
    if (o.type === "relay" && !relay) {
      const first = "relayFirstTick" in rules ? rules.relayFirstTick : undefined;
      relay = {
        id: o.id,
        x: o.x,
        y: o.y,
        entityId: o.entityId,
        visible: o.visible,
        up: o.up,
        opensAt: !o.up && first !== undefined && view.tick < first ? first : null,
        owner: o.owner,
        lockedUntil: o.lockedUntilTick,
        captureRadius: o.captureRadius,
        capturing: o.capturingTeam,
        progress: o.capturingTeam !== null ? o.captureProgress : null,
      };
      objectives.push({ id: o.id, type: o.type, x: o.x, y: o.y, entityId: o.entityId, owner: o.owner, lane: null });
    } else if (o.type === "wrecker" && !wrecker) {
      const e = o.visible && o.up ? byId.get(o.entityId) : undefined;
      wrecker = {
        id: o.id,
        x: o.x,
        y: o.y,
        entityId: o.entityId,
        visible: o.visible,
        up: o.up,
        respawnTick: o.respawnTick,
        lastTakenBy: o.owner,
        lane: o.lane,
        leash: "wreckerLeash" in rules && rules.wreckerLeash !== undefined ? rules.wreckerLeash : 10,
        seen: e ? { x: e.x, y: e.y, integrity: e.integrity, maxIntegrity: e.maxIntegrity, targetId: e.targetId } : null,
      };
      objectives.push({ id: o.id, type: o.type, x: o.x, y: o.y, entityId: o.entityId, owner: o.owner, lane: o.lane });
    }
  }

  const listed = (view as PlayerView & { camps?: { id: string; alive: boolean; respawnTick: number | null }[] }).camps;
  const respawnOf = (type: string): number => ("respawnByType" in rules ? rules.respawnByType?.[type] : undefined) ?? rules.respawnTicks;
  const lies = "pickupTicks" in rules && rules.pickupTicks ? rules.pickupTicks : null;
  const camps: CampState[] = map.camps.map((c, i) => {
    const mem = memory.last.get(c.id);
    const seen = members.get(i);
    let phase: CampPhase;
    let respawnTick: number | null = mem?.respawnTick ?? null;
    const given = listed?.find((x) => x.id === c.id);
    // A camp's fresh drop lying at its post: the camp fell when the pickup did.
    const fresh = c.buff && lies !== null ? pickups.find((p) => !p.dropped && p.buff === c.buff && Math.hypot(p.x - c.x, p.y - c.y) < 1.5) : undefined;
    if (given) {
      phase = given.alive ? (seen?.fighting ? "fighting" : "up") : "cleared";
      respawnTick = given.alive ? null : given.respawnTick;
    } else if (seen && seen.n > 0) {
      phase = seen.fighting ? "fighting" : "up";
      respawnTick = null;
    } else if (fresh && lies !== null) {
      phase = "cleared";
      respawnTick = view.tick - (lies - fresh.expiresIn) + respawnOf(c.type);
    } else if (sees(c.x, c.y)) {
      if (view.tick < rules.firstSpawnTicks) {
        phase = "waiting";
        respawnTick = rules.firstSpawnTicks;
      } else {
        phase = "cleared";
        // Cleared while we watched: it returns a respawn period after its last member was seen.
        if (mem && (mem.phase === "up" || mem.phase === "fighting")) respawnTick = mem.seenMembersTick + respawnOf(c.type);
        else if (respawnTick !== null && view.tick >= respawnTick) respawnTick = null;
      }
    } else {
      const before = view.tick < rules.firstSpawnTicks;
      if (!mem || (mem.phase === "waiting" && !before)) phase = before ? "waiting" : "unknown";
      else phase = mem.phase === "fighting" ? "up" : mem.phase;
    }
    memory.last.set(c.id, { phase, respawnTick, seenMembersTick: seen && seen.n > 0 ? view.tick : (mem?.seenMembersTick ?? -1) });
    return { id: c.id, type: c.type, x: c.x, y: c.y, phase, members: seen?.n ?? 0, respawnTick };
  });
  return { tick: view.tick, pickups, carriers, ownBuffs, sensors, relay, wrecker, mechs, objectives, camps };
}

// ---------------------------------------------------------------------------------------------------------------
// Announcements

export interface Announcement {
  /** One line for the HUD banner. */
  text: string;
  /** Colour of the banner: the team it is about, null for neutral (cool white). */
  team: TeamName | null;
  objective: "relay" | "wrecker";
  change: "captured" | "spawned" | "taken";
  /** Where the minimap pings: the objective, or the lane the mech goes to. */
  at: { x: number; y: number };
  lane: string | null;
  /**
   * Its sounds: the map ping for everybody (the sound list has no Relay, Wrecker-up or mech sound of its own), and
   * for the Wrecker standing up a heavy step at the pit (placed: heard where the camera is near).
   */
  sounds: { id: string; x?: number; y?: number }[];
}

function laneName(lane: string | null): string {
  return lane ? `the ${lane} lane` : "a lane";
}

/** Where a lane's route starts towards the enemy for a team: the minimap pings the lane at its middle. */
function laneMiddle(map: MapData, lane: string | null): { x: number; y: number } | null {
  const l = map.lanes.find((x) => x.id === lane);
  if (!l || l.waypoints.length === 0) return null;
  return l.waypoints[Math.floor(l.waypoints.length / 2)];
}

/**
 * The public objective events of a view as announcements (pure). Only `objective` events count: the core sends
 * them to both teams (who holds the Relay, that the Wrecker stands, who took it and where its mech goes); a capture
 * in progress, a fight at the Wrecker or a buff changing hands are never announced.
 */
export function announcementsOf(events: ViewEvent[], myTeam: TeamName, map: MapData): Announcement[] {
  const out: Announcement[] = [];
  const relay = map.objectives.find((o) => o.type === "relay");
  const pit = map.objectives.find((o) => o.type === "wrecker");
  for (const ev of events) {
    if (ev.type !== "objective") continue;
    const own = ev.team === myTeam;
    if (ev.objective === "relay" && ev.change === "captured" && ev.team) {
      out.push({
        text: own ? "Your team holds the Relay" : "The enemy took the Relay",
        team: ev.team,
        objective: "relay",
        change: "captured",
        at: relay ? { x: relay.x, y: relay.y } : { x: 0, y: 0 },
        lane: null,
        sounds: [{ id: own ? "obj_relay_own" : "obj_relay_enemy" }],
      });
    } else if (ev.objective === "wrecker" && ev.change === "spawned") {
      const at = pit ? { x: pit.x, y: pit.y } : { x: 0, y: 0 };
      out.push({ text: "The Wrecker stands in its pit", team: null, objective: "wrecker", change: "spawned", at, lane: null, sounds: [{ id: "obj_wrecker_spawn" }, { id: "wrecker_step", x: at.x, y: at.y }] });
    } else if (ev.objective === "wrecker" && ev.change === "taken" && ev.team) {
      const at = laneMiddle(map, ev.lane) ?? (pit ? { x: pit.x, y: pit.y } : { x: 0, y: 0 });
      out.push({
        text: own ? `Your team took the Wrecker: its mech joins ${laneName(ev.lane)}` : `The enemy took the Wrecker: its mech comes down ${laneName(ev.lane)}`,
        team: ev.team,
        objective: "wrecker",
        change: "taken",
        at,
        lane: ev.lane,
        sounds: [{ id: own ? "obj_wrecker_own" : "obj_wrecker_enemy" }],
      });
    }
  }
  return out;
}

// ---------------------------------------------------------------------------------------------------------------
// The minimap's objective marks

export type MinimapMark =
  | { kind: "relay"; x: number; y: number; owner: TeamName | null; locked: boolean; capturing: TeamName | null; progress: number | null; opensIn: number | null }
  | { kind: "wrecker"; x: number; y: number; up: boolean; fighting: boolean; returnsIn: number | null }
  | { kind: "pickup"; x: number; y: number; buff: string; dropped: boolean }
  | { kind: "mech"; x: number; y: number; team: TeamName };

/** What the minimap draws for the objectives, from the world state (pure; seconds from ticks). */
export function minimapMarks(state: WorldState, tickRate: number): MinimapMark[] {
  const out: MinimapMark[] = [];
  const r = state.relay;
  if (r) {
    out.push({
      kind: "relay",
      x: r.x,
      y: r.y,
      owner: r.owner,
      locked: r.lockedUntil !== null,
      capturing: r.capturing,
      progress: r.progress,
      opensIn: r.opensAt !== null ? Math.max(0, Math.ceil((r.opensAt - state.tick) / tickRate)) : null,
    });
  }
  const w = state.wrecker;
  if (w) {
    out.push({
      kind: "wrecker",
      x: w.x,
      y: w.y,
      up: w.up,
      fighting: w.seen !== null && w.seen.targetId !== null,
      returnsIn: !w.up && w.respawnTick !== null ? Math.max(0, Math.ceil((w.respawnTick - state.tick) / tickRate)) : null,
    });
  }
  for (const p of state.pickups) out.push({ kind: "pickup", x: p.x, y: p.y, buff: p.buff, dropped: p.dropped });
  for (const m of state.mechs) out.push({ kind: "mech", x: m.x, y: m.y, team: m.team });
  return out;
}

/** "1:05", "0:09": a countdown in minutes and seconds (rounded up, never negative). */
export function clockOf(ticks: number, tickRate: number): string {
  const s = Math.max(0, Math.ceil(ticks / tickRate));
  return `${Math.floor(s / 60)}:${String(s % 60).padStart(2, "0")}`;
}
