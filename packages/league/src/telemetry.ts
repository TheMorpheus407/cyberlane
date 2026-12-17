// What players actually did in a match, counted from the authoritative event record: hits and damage by target
// class and by source (basic attack or Program), last hits, metres walked, damage taken. The price function
// prices recharge sources by "the highest rate reachable in play" and attacks by the share of time they land on
// each class of target; these counts are where those numbers come from (cli/rates.ts).
import type { Entity, MatchContext, SimEvent, World } from "@cyberlane/sim";
import { getEntity } from "@cyberlane/sim";

/** Target classes as recharge sources name them, plus structures. */
export const TARGET_CLASSES = ["enemyOperative", "enemyDrone", "ownDrone", "neutral", "structure"] as const;

export interface SeatTelemetry {
  seat: number;
  /** Seconds the Operative was alive. */
  aliveSeconds: number;
  /** Metres walked on its own feet. */
  metres: number;
  /** Basic attacks the Operative could have made while alive, at the fire rate it had at each moment. */
  attackSlots: number;
  /** Maximum Integrity summed over the seconds alive: divided by `aliveSeconds` it is the mean size of the pool. */
  maxIntegritySeconds: number;
  /** Seconds alive without walking, and seconds alive inside a cover patch. */
  stillSeconds: number;
  coverSeconds: number;
  /** Exchanges of damage with enemy Operatives: how many, and how long they lasted in all. */
  engagements: number;
  engagedSeconds: number;
  /** Direct hits and damage dealt, by target class, for basic attacks and for Programs. */
  attackHits: Record<string, number>;
  programHits: Record<string, number>;
  attackDamage: Record<string, number>;
  programDamage: Record<string, number>;
  /** Integrity lost, by the class of what dealt it (enemyOperative, enemyDrone, neutral, structure). */
  damageTaken: Record<string, number>;
  /** Killing blows on enemy Drones by basic attack and by Program, and denies. */
  lastHitsByAttack: number;
  lastHitsByProgram: number;
  denies: number;
  /** Kills plus assists. */
  takedowns: number;
  casts: number;
}

function zero(): Record<string, number> {
  const r: Record<string, number> = {};
  for (const c of TARGET_CLASSES) r[c] = 0;
  return r;
}

/** Sources of damage as the team numbers tell them apart. */
export const DAMAGE_SOURCES = ["attack", "program", "drone", "structure"] as const;

/**
 * What a team did to the lane: where the damage to structures and to Drones came from, and how long its Drones
 * and Operatives stood at enemy structures. These are the numbers behind "what does a cleared wave buy"
 * (cli/anatomy.ts).
 */
export interface TeamTelemetry {
  team: number;
  /** Damage dealt to enemy structures by basic attacks of Operatives, by Programs and by Drones. */
  structureDamage: Record<string, number>;
  /** Damage dealt to enemy Drones, by the same sources and by structures. */
  droneDamage: Record<string, number>;
  /** Damage dealt to enemy Operatives, by the same sources. */
  operativeDamage: Record<string, number>;
  /** Seconds lived by the team's Drones, and the part of them spent in the attack range of a standing enemy structure. */
  droneSeconds: number;
  droneSecondsAtStructure: number;
  /**
   * Seconds the team's Operatives spent in the attack range of a standing enemy structure, and the part of them
   * with at least two Drones of their team in that range too (the structure shoots Drones first).
   */
  operativeSecondsAtStructure: number;
  operativeSecondsCovered: number;
}

export interface TelemetryCollector {
  /** Call after every tick. */
  tick(world: World): void;
  /** Call at every window boundary, before the events of the window are cleared, and once at the end. */
  window(world: World): void;
  result(): SeatTelemetry[];
  teams(): TeamTelemetry[];
}

interface Known {
  kind: string;
  team: number;
  seat: number;
}

function classOf(team: number, e: Known): string {
  if (e.kind === "operative") return e.team !== team ? "enemyOperative" : "";
  if (e.kind === "drone") return e.team !== team ? "enemyDrone" : "ownDrone";
  if (e.kind === "neutral") return "neutral";
  if (e.kind === "structure") return e.team !== team ? "structure" : "";
  return "";
}

export function createTelemetry(ctx: MatchContext, world: World): TelemetryCollector {
  const seats: SeatTelemetry[] = world.players.map((p) => ({
    seat: p.seat,
    aliveSeconds: 0,
    metres: 0,
    attackSlots: 0,
    maxIntegritySeconds: 0,
    stillSeconds: 0,
    coverSeconds: 0,
    engagements: 0,
    engagedSeconds: 0,
    attackHits: zero(),
    programHits: zero(),
    attackDamage: zero(),
    programDamage: zero(),
    damageTaken: zero(),
    lastHitsByAttack: 0,
    lastHitsByProgram: 0,
    denies: 0,
    takedowns: 0,
    casts: 0,
  }));
  const zeroSources = (): Record<string, number> => {
    const r: Record<string, number> = {};
    for (const s of DAMAGE_SOURCES) r[s] = 0;
    return r;
  };
  const teams: TeamTelemetry[] = [0, 1].map((team) => ({ team, structureDamage: zeroSources(), droneDamage: zeroSources(), operativeDamage: zeroSources(), droneSeconds: 0, droneSecondsAtStructure: 0, operativeSecondsAtStructure: 0, operativeSecondsCovered: 0 }));
  const sourceOf = (kind: string): string => (kind === "basicAttack" ? "attack" : kind === "drone" ? "drone" : kind === "structure" ? "structure" : kind === "neutral" ? "" : "program");
  const dt = 1 / ctx.rules.tickRate;
  // Engagements: damage between two enemy Operatives, in either direction, with no more than five seconds
  // between two events. A lone event counts as an engagement of one second.
  const gap = 5 * ctx.rules.tickRate;
  const open = world.players.map(() => ({ start: -1, last: -1 }));
  const close = (seat: number): void => {
    const o = open[seat];
    if (o.start < 0) return;
    seats[seat].engagedSeconds += (o.last - o.start) * dt + 1;
    o.start = -1;
  };
  const exchange = (seat: number, tick: number): void => {
    const o = open[seat];
    if (o.start >= 0 && tick - o.last > gap) close(seat);
    if (o.start < 0) {
      o.start = tick;
      seats[seat].engagements++;
    }
    o.last = tick;
  };
  // The last damage a seat dealt to a unit says whether a killing blow was an attack or a Program.
  const lastSource = new Map<number, { seat: number; program: boolean }>();
  // Units are dropped from the world in the tick they die, so their class is remembered here by id.
  const known = new Map<number, Known>();
  let maxId = 0;
  const learn = (w: World): void => {
    const list = w.entities;
    let top = maxId;
    for (let i = list.length - 1; i >= 0 && list[i].id > maxId; i--) {
      const e: Entity = list[i];
      known.set(e.id, { kind: e.kind, team: e.team, seat: e.seat });
      if (e.id > top) top = e.id;
    }
    maxId = top;
  };
  learn(world);
  return {
    tick(w: World): void {
      learn(w);
      for (const p of w.players) {
        const e = getEntity(w, p.entityId);
        if (!e || !e.alive) continue;
        seats[p.seat].aliveSeconds += dt;
        seats[p.seat].metres += e.walked;
        if (e.atkCooldown > 0) seats[p.seat].attackSlots += 1 / e.atkCooldown;
        seats[p.seat].maxIntegritySeconds += e.maxHp * dt;
        if (e.walked === 0) seats[p.seat].stillSeconds += dt;
        if (e.coverId !== -1) seats[p.seat].coverSeconds += dt;
      }
      // Sampled once per ten ticks: who stands at whose structures.
      if (w.tick % 10 !== 0) return;
      const step = 10 * dt;
      for (const s of w.structures) {
        if (!s.alive) continue;
        const foe = teams[1 - s.team];
        let drones = 0;
        const inRange = (e: Entity): boolean => {
          const reach = s.atkRange + e.radius;
          return (e.x - s.x) * (e.x - s.x) + (e.y - s.y) * (e.y - s.y) <= reach * reach;
        };
        for (const e of w.entities) if (e.kind === "drone" && e.alive && e.team !== s.team && inRange(e)) drones++;
        foe.droneSecondsAtStructure += drones * step;
        for (const p of w.players) {
          const e = getEntity(w, p.entityId);
          if (!e || !e.alive || e.team === s.team || !inRange(e)) continue;
          foe.operativeSecondsAtStructure += step;
          if (drones >= 2) foe.operativeSecondsCovered += step;
        }
      }
      for (const e of w.entities) if (e.kind === "drone" && e.alive && (e.team === 0 || e.team === 1)) teams[e.team].droneSeconds += step;
    },
    window(w: World): void {
      lastSource.clear();
      for (const ev of w.events as SimEvent[]) {
        if (ev.type === "damage") {
          const inst = ev.instance;
          const target = known.get(ev.targetId);
          if (!target) continue;
          const source = sourceOf(inst.sourceKind);
          if (source !== "" && (inst.attackerTeam === 0 || inst.attackerTeam === 1) && target.team !== inst.attackerTeam) {
            if (target.kind === "structure") teams[inst.attackerTeam].structureDamage[source] += ev.amount;
            else if (target.kind === "drone") teams[inst.attackerTeam].droneDamage[source] += ev.amount;
            else if (target.kind === "operative") teams[inst.attackerTeam].operativeDamage[source] += ev.amount;
          }
          if (inst.attackerSeat >= 0) {
            const t = seats[inst.attackerSeat];
            const cls = classOf(inst.attackerTeam, target);
            const viaAttack = inst.sourceKind === "basicAttack";
            if (cls !== "") {
              if (viaAttack) {
                t.attackHits[cls]++;
                t.attackDamage[cls] += ev.amount;
              } else {
                if (inst.directHit === true) t.programHits[cls]++;
                t.programDamage[cls] += ev.amount;
              }
            }
            lastSource.set(ev.targetId, { seat: inst.attackerSeat, program: !viaAttack });
          }
          if (target.kind === "operative" && target.seat >= 0) {
            let from = "";
            if (inst.attackerSeat >= 0) {
              from = inst.attackerTeam !== target.team ? "enemyOperative" : "";
              if (from !== "") {
                exchange(inst.attackerSeat, ev.tick);
                exchange(target.seat, ev.tick);
              }
            } else if (inst.sourceKind === "drone") from = "enemyDrone";
            else if (inst.sourceKind === "neutral") from = "neutral";
            else from = "structure";
            if (from !== "") seats[target.seat].damageTaken[from] += ev.amount;
          }
        } else if (ev.type === "lastHit") {
          const t = seats[ev.seat];
          if (ev.denied) t.denies++;
          else {
            const src = lastSource.get(ev.entityId);
            if (src !== undefined && src.seat === ev.seat && src.program) t.lastHitsByProgram++;
            else t.lastHitsByAttack++;
          }
        } else if (ev.type === "kill") {
          if (ev.killerSeat >= 0) seats[ev.killerSeat].takedowns++;
          for (const s of ev.assistSeats) seats[s].takedowns++;
        } else if (ev.type === "cast") {
          seats[ev.seat].casts++;
        }
      }
    },
    result(): SeatTelemetry[] {
      for (const s of seats) close(s.seat);
      return seats;
    },
    teams(): TeamTelemetry[] {
      return teams;
    },
  };
}
