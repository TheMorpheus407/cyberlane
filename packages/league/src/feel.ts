// What a match feels like to the one who plays a seat, counted from the authoritative world: how soon the first
// purchase comes, how Credits flow, how long a kill takes, how long death and the trip home keep a player out of
// the match, and how much of the time nothing happens. A balance table says who wins; these numbers say whether
// the minutes in between are worth playing (balance round 3, "what a player feels").
import type { Entity, MatchContext, World } from "@cyberlane/sim";
import { getEntity, inOwnBase, mitigate } from "@cyberlane/sim";
import type { MatchObserver } from "./match.ts";

/** Seconds without damage between enemy Operatives after which the next hit opens a new engagement. */
export const ENGAGEMENT_GAP_SECONDS = 5;
/** A stretch without an attack, a cast, a last hit or damage taken counts as "nothing happens" from this length on. */
export const IDLE_SECONDS = 10;
/** A trip home is over when the Operative is this close to where it left, or acts again. */
export const BACK_METRES = 12;
/** Purchases this early are the starting purchase. */
export const START_SECONDS = 5;
export const SLICE_SECONDS = 120;
export const PRICE_MINUTES = [2, 4, 6, 8, 10, 12];
export const REFERENCE_MINUTES = [3, 6, 9, 12];
/** The early lane: what Drones, Operatives and towers take from a seat is counted for this long. */
export const LANE_SECONDS = 600;

export interface Death {
  second: number;
  respawnSeconds: number;
  /** From the first damage of an enemy Operative in the engagement to the death; null if no Operative took part. */
  ttkSeconds: number | null;
  attackHits: number;
  programHits: number;
  underTower: boolean;
  /** Own structures destroyed while this death lasted. */
  structuresLost: number;
  /** What dealt the killing blow: "basicAttack", "program", "drone", "structure", ... (SourceKind). */
  source: string;
}

export interface Trip {
  second: number;
  via: "uplink" | "walk";
  /** Uplink only: the channel ended at home, was broken, or the Operative died on the way. */
  outcome: "completed" | "broken" | "died";
  integrityShare: number;
  credits: number;
  shopped: boolean;
  /** From the start of the channel to being back within BACK_METRES of the place it left; null if it never came back. */
  backSeconds: number | null;
  /** From the last thing it did in the lane to the first thing it did after coming back. */
  awaySeconds: number | null;
}

export interface Slice {
  earned: number;
  lastHits: number;
  takedowns: number;
  passive: number;
}

export interface SeatFeel {
  seat: number;
  team: number;
  firstPurchaseSecond: number | null;
  firstPurchaseCredits: number;
  firstProgramSecond: number | null;
  purchases: number;
  purchasesWhileDead: number;
  slices: Slice[];
  priceAt: number[];
  /** Credits held, as a share of everything earned so far, averaged over the match. */
  unspentShare: number;
  deaths: Death[];
  trips: Trip[];
  aliveSeconds: number;
  deadSeconds: number;
  baseSeconds: number;
  idleSeconds: number;
  lastHits: number;
  /** Enemy Drones that died within BACK_METRES of the living Operative. */
  dronesDiedNear: number;
  /** Integrity lost in the first LANE_SECONDS, by what dealt it. */
  laneTaken: { drone: number; operative: number; structure: number };
}

export interface MatchFeel {
  seconds: number;
  firstContactSecond: number | null;
  firstBloodSecond: number | null;
  kills: number;
  structures: { team: number; id: string; second: number }[];
  /** Seconds one Operative's basic attacks need for the Operative opposite, both standing still, at REFERENCE_MINUTES. */
  referenceTtk: { minute: number; seconds: number }[];
  /** Second of the last change of the side that leads in Credits earned; 0 if the lead never changed hands. */
  lastLeadChangeSecond: number;
  /** Team ahead in Credits earned at minute 4, or -1. */
  leaderAt4: number;
  seats: SeatFeel[];
}

export interface FeelCollector extends MatchObserver {
  result(world: World): MatchFeel;
}

interface SeatState {
  alive: boolean;
  inBase: boolean;
  lastAction: number;
  engStart: number;
  engLast: number;
  attackHits: number;
  programHits: number;
  openDeath: Death | null;
  trip: (Trip & { tick: number; x: number; y: number; arrived: boolean; price: number; leftAction: number }) | null;
  unspentSum: number;
  ticks: number;
  /** Index of the running two-minute slice, what the seat had earned when it began, and what it has earned now. */
  sliceIndex: number;
  sliceBase: number;
  earned: number;
}

export function createFeel(ctx: MatchContext, world: World): FeelCollector {
  const rate = ctx.rules.tickRate;
  const sec = (ticks: number): number => ticks / rate;
  const uplinkId = ctx.balance.innateUplink?.enabled ? (ctx.balance.innateUplink.definition as { id: string }).id : "uplink";
  const gap = ENGAGEMENT_GAP_SECONDS * rate;
  const seats: SeatFeel[] = world.players.map((p) => ({ seat: p.seat, team: p.team, firstPurchaseSecond: null, firstPurchaseCredits: 0, firstProgramSecond: null, purchases: 0, purchasesWhileDead: 0, slices: [], priceAt: [], unspentShare: 0, deaths: [], trips: [], aliveSeconds: 0, deadSeconds: 0, baseSeconds: 0, idleSeconds: 0, lastHits: 0, dronesDiedNear: 0, laneTaken: { drone: 0, operative: 0, structure: 0 } }));
  const state: SeatState[] = world.players.map(() => ({ alive: true, inBase: true, lastAction: 0, engStart: -1, engLast: -1, attackHits: 0, programHits: 0, openDeath: null, trip: null, unspentSum: 0, ticks: 0, sliceIndex: 0, sliceBase: 0, earned: 0 }));
  const match: MatchFeel = { seconds: 0, firstContactSecond: null, firstBloodSecond: null, kills: 0, structures: [], referenceTtk: [], lastLeadChangeSecond: 0, leaderAt4: -1, seats };
  const programs = world.players.map((p) => p.build.programs.length);
  let lead = 0;
  // Units leave the world in the tick they die, so the seat and place of every Operative and Drone is kept by id.
  const seatOf = new Map<number, number>();
  for (const p of world.players) seatOf.set(p.entityId, p.seat);
  let drones = new Map<number, { team: number; x: number; y: number }>();
  const body = (w: World, seat: number): Entity => getEntity(w, w.players[seat].entityId) as Entity;
  const slice = (seat: number, tick: number): Slice => {
    const list = seats[seat].slices;
    const i = Math.floor(sec(tick) / SLICE_SECONDS);
    while (list.length <= i) list.push({ earned: 0, lastHits: 0, takedowns: 0, passive: 0 });
    return list[i];
  };
  const acted = (seat: number, tick: number): void => {
    const s = state[seat];
    if (tick - s.lastAction >= IDLE_SECONDS * rate) seats[seat].idleSeconds += sec(tick - s.lastAction);
    s.lastAction = tick;
    if (s.trip && s.trip.arrived && !s.inBase) closeTrip(seat, tick, true);
  };
  const closeTrip = (seat: number, tick: number, back: boolean): void => {
    const s = state[seat];
    const t = s.trip;
    if (!t) return;
    s.trip = null;
    const trip: Trip = { second: t.second, via: t.via, outcome: t.outcome, integrityShare: t.integrityShare, credits: t.credits, shopped: world.players[seat].price > t.price, backSeconds: t.backSeconds, awaySeconds: null };
    if (back) {
      trip.backSeconds = trip.backSeconds ?? sec(tick - t.tick);
      trip.awaySeconds = sec(tick - t.leftAction);
    }
    seats[seat].trips.push(trip);
  };
  const openTrip = (w: World, seat: number, via: Trip["via"]): void => {
    const p = w.players[seat];
    const e = body(w, seat);
    closeTrip(seat, w.tick, false);
    state[seat].trip = { second: sec(w.tick), via, outcome: via === "walk" ? "completed" : "broken", integrityShare: e.maxHp > 0 ? e.hp / e.maxHp : 0, credits: p.credits, shopped: false, backSeconds: null, awaySeconds: null, tick: w.tick, x: e.x, y: e.y, arrived: via === "walk", price: p.price, leftAction: state[seat].lastAction };
  };
  return {
    tick(w: World): void {
      const earned = [0, 0];
      for (const p of w.players) {
        const e = body(w, p.seat);
        const f = seats[p.seat];
        const s = state[p.seat];
        earned[p.team] += p.earned;
        s.unspentSum += p.earned > 0 ? p.credits / p.earned : 0;
        s.ticks++;
        const index = Math.floor(sec(w.tick) / SLICE_SECONDS);
        if (index !== s.sliceIndex) {
          s.sliceIndex = index;
          s.sliceBase = s.earned;
        }
        s.earned = p.earned;
        slice(p.seat, w.tick).earned = p.earned - s.sliceBase;
        if (!e.alive) {
          f.deadSeconds += 1 / rate;
          if (s.alive && s.trip) {
            s.trip.outcome = s.trip.arrived ? s.trip.outcome : "died";
            closeTrip(p.seat, w.tick, false);
          }
          s.alive = false;
          continue;
        }
        if (!s.alive) {
          // Back from the dead: the wait for the lane to come back is not "nothing happens" before the respawn.
          s.alive = true;
          s.lastAction = w.tick;
          s.openDeath = null;
          s.inBase = true;
        }
        f.aliveSeconds += 1 / rate;
        const home = inOwnBase(ctx, e);
        if (home) f.baseSeconds += 1 / rate;
        const t = s.trip;
        if (home && !s.inBase) {
          if (t && !t.arrived) {
            t.arrived = true;
            t.outcome = "completed";
          } else if (!t && w.tick > START_SECONDS * rate) openTrip(w, p.seat, "walk");
        } else if (t && !t.arrived && p.channel === null && p.casting === null && w.tick - t.tick > rate) {
          closeTrip(p.seat, w.tick, false);
        } else if (t && t.arrived && !home && t.backSeconds === null && (e.x - t.x) * (e.x - t.x) + (e.y - t.y) * (e.y - t.y) <= BACK_METRES * BACK_METRES) {
          t.backSeconds = sec(w.tick - t.tick);
        }
        s.inBase = home;
        if (p.build.programs.length > programs[p.seat] && f.firstProgramSecond === null) f.firstProgramSecond = sec(w.tick);
        programs[p.seat] = p.build.programs.length;
      }
      const now = earned[0] === earned[1] ? lead : earned[0] > earned[1] ? 1 : -1;
      if (now !== lead && lead !== 0) match.lastLeadChangeSecond = sec(w.tick);
      lead = now;
      for (let i = 0; i < PRICE_MINUTES.length; i++) if (w.tick === PRICE_MINUTES[i] * 60 * rate) for (const p of w.players) seats[p.seat].priceAt[i] = p.price;
      if (w.tick === 4 * 60 * rate) match.leaderAt4 = lead === 0 ? -1 : lead > 0 ? 0 : 1;
      for (const minute of REFERENCE_MINUTES) {
        if (w.tick !== minute * 60 * rate) continue;
        // Seat against the seat opposite: mitigated damage per second of basic attacks against full Integrity.
        let sum = 0;
        for (const p of w.players) {
          const a = body(w, p.seat);
          const b = body(w, (p.seat + ctx.teamSize) % ctx.seats);
          const perSecond = (mitigate(ctx.rules.mitigationBase, a.atkDamage, "kinetic", b.plating, b.firewall, a.kineticPen) * rate) / Math.max(1, a.atkCooldown);
          sum += b.maxHp / perSecond;
        }
        match.referenceTtk.push({ minute, seconds: sum / ctx.seats });
      }
    },
    window(w: World): void {
      const passive = (ctx.rules.credits.passivePerSecond * ctx.windowTicks) / rate;
      for (const p of w.players) slice(p.seat, w.tick).passive += passive;
      for (const ev of w.events) {
        if (ev.type === "damage") {
          const from = ev.instance.attackerSeat;
          const to = seatOf.get(ev.targetId);
          if (from >= 0) acted(from, ev.tick);
          if (to === undefined) continue;
          acted(to, ev.tick);
          if (ev.tick < LANE_SECONDS * rate && ev.instance.attackerTeam !== w.players[to].team) {
            const lane = seats[to].laneTaken;
            const kind = ev.instance.sourceKind;
            if (kind === "drone") lane.drone += ev.amount;
            else if (kind === "structure") lane.structure += ev.amount;
            else if (from >= 0) lane.operative += ev.amount;
          }
          if (from < 0 || w.players[from].team === w.players[to].team) continue;
          const s = state[to];
          if (match.firstContactSecond === null) match.firstContactSecond = sec(ev.tick);
          if (s.engStart < 0 || ev.tick - s.engLast > gap) {
            s.engStart = ev.tick;
            s.attackHits = 0;
            s.programHits = 0;
          }
          s.engLast = ev.tick;
          if (ev.instance.sourceKind === "basicAttack") s.attackHits++;
          else if (ev.instance.directHit === true) s.programHits++;
        } else if (ev.type === "kill") {
          const s = state[ev.victimSeat];
          const e = body(w, ev.victimSeat);
          const engaged = s.engStart >= 0 && ev.tick - s.engLast <= gap;
          const underTower = w.structures.some((t) => t.alive && t.team !== e.team && (t.x - e.x) * (t.x - e.x) + (t.y - e.y) * (t.y - e.y) <= (t.atkRange + e.radius) * (t.atkRange + e.radius));
          const death: Death = { second: sec(ev.tick), respawnSeconds: Math.max(0, sec(e.respawnTick - ev.tick)), ttkSeconds: engaged ? sec(ev.tick - s.engStart) : null, attackHits: engaged ? s.attackHits : 0, programHits: engaged ? s.programHits : 0, underTower, structuresLost: 0, source: ev.source };
          seats[ev.victimSeat].deaths.push(death);
          s.openDeath = death;
          s.engStart = -1;
          match.kills++;
          if (match.firstBloodSecond === null) match.firstBloodSecond = sec(ev.tick);
          const credits = ctx.rules.credits;
          if (ev.killerSeat >= 0) slice(ev.killerSeat, ev.tick).takedowns += credits.kill;
          for (const a of ev.assistSeats) slice(a, ev.tick).takedowns += Math.floor(credits.assistShared / ev.assistSeats.length);
        } else if (ev.type === "lastHit") {
          acted(ev.seat, ev.tick);
          if (ev.denied) continue;
          slice(ev.seat, ev.tick).lastHits += ev.credits;
          if (drones.has(ev.entityId)) seats[ev.seat].lastHits++;
        } else if (ev.type === "cast") {
          acted(ev.seat, ev.tick);
          if (ev.program === uplinkId) openTrip(w, ev.seat, "uplink");
        } else if (ev.type === "purchase" && ev.cost > 0 && ev.tick > START_SECONDS * rate) {
          const f = seats[ev.seat];
          f.purchases++;
          if (!body(w, ev.seat).alive) f.purchasesWhileDead++;
          if (f.firstPurchaseSecond === null) {
            f.firstPurchaseSecond = sec(ev.tick);
            f.firstPurchaseCredits = w.players[ev.seat].credits + ev.cost - ev.refund;
          }
        } else if (ev.type === "structure" && ev.change === "destroyed") {
          const fallen = w.structures.find((t) => t.id === ev.structureId);
          const team = fallen ? fallen.team : 1 - ev.byTeam;
          match.structures.push({ team, id: ev.mapId, second: sec(ev.tick) });
          for (const p of w.players) if (p.team === team && state[p.seat].openDeath) (state[p.seat].openDeath as Death).structuresLost++;
        }
      }
      const next = new Map<number, { team: number; x: number; y: number }>();
      for (const e of w.entities) if (e.kind === "drone" && e.alive && !e.removed && (e.team === 0 || e.team === 1)) next.set(e.id, { team: e.team, x: e.x, y: e.y });
      for (const [id, d] of drones) {
        if (next.has(id)) continue;
        for (const p of w.players) {
          const e = body(w, p.seat);
          if (p.team !== d.team && e.alive && (e.x - d.x) * (e.x - d.x) + (e.y - d.y) * (e.y - d.y) <= BACK_METRES * BACK_METRES) seats[p.seat].dronesDiedNear++;
        }
      }
      drones = next;
    },
    result(w: World): MatchFeel {
      match.seconds = sec(w.tick);
      for (const p of w.players) {
        const f = seats[p.seat];
        const s = state[p.seat];
        closeTrip(p.seat, w.tick, false);
        if (s.alive && w.tick - s.lastAction >= IDLE_SECONDS * rate) f.idleSeconds += sec(w.tick - s.lastAction);
        f.unspentShare = s.ticks > 0 ? s.unspentSum / s.ticks : 0;
      }
      return match;
    },
  };
}
