// Jungler: clears camps by what they are worth for the time they take, and plays its lane while none is up.
// It learns the state of a camp only by looking: a camp it finds empty is assumed to return one respawn later.
//
// Worth (M5): the Credits of the camp plus, for a buff camp, a guess of what the buff is worth (the pickup falls
// at the camp's post and is collected by objectives.ts). Buff camps of the enemy half are on the list once the
// match is a few minutes old, while the bot is healthy and no enemy is near.
import type { Command, EntityView, PlayerView } from "@cyberlane/sim";
import type { Bot, BotInit } from "../api.ts";
import type { Brain } from "../brain.ts";
import { attack, createBrain, moveTo } from "../brain.ts";
import { homeLogic } from "../home.ts";
import { laneField } from "../lane.ts";
import { dist } from "../geometry.ts";
import { mechLane, objectiveField } from "../objectives.ts";

interface CampMemory {
  type: string;
  x: number;
  y: number;
  buff: string | null;
  /** On the bot's own half of the map. */
  own: boolean;
  /** Ticks until the camp returns after it was cleared. */
  respawn: number;
  /** Tick from which the bot expects the camp to be up. */
  nextUp: number;
}

/** Radius around a camp centre within which neutrals count as its members. */
const CAMP_RADIUS = 6;
const CAMPS_PER_LANE_VISIT = 3;
const LANE_VISIT_SECONDS = 45;
/** What a buff is counted as, in Credits, when a camp is chosen. First guesses. */
const BUFF_WORTH: Record<string, number> = { BITE: 70, ESCORT: 40, OVERCLOCK: 70 };
/** OVERCLOCK on a build without charges only keeps it from the enemy. */
const BUFF_WORTH_UNUSED = 15;
const INVADE_AFTER_SECONDS = 240;
const INVADE_SHARE = 0.7;
const INVADE_CLEAR = 18;
const INVADE_RETRY_SECONDS = 30;
/** A walk through the alleys is longer than the straight line. */
const DETOUR = 1.3;

interface Duty {
  cleared: number;
  laneUntil: number;
}

function members(view: PlayerView, camp: CampMemory): EntityView[] {
  return view.entities.filter(
    (e) => e.kind === "neutral" && !e.inert && e.subtype === camp.type && dist(e.x, e.y, camp.x, camp.y) <= CAMP_RADIUS,
  );
}

function myRate(b: Brain, view: PlayerView): number {
  return (view.self.attackDamage * b.init.tickRate) / view.self.attackCooldown;
}

/** Integrity the bot wants before it starts a camp, from the published camp numbers. */
function integrityNeeded(b: Brain, view: PlayerView, camp: CampMemory): number {
  const bal = b.init.balance;
  const type = bal.camps.types[camp.type];
  if (!type) return 0;
  const me = view.self;
  const clearTime = (type.count * type.integrity) / myRate(b, view);
  const incoming = (type.count * type.attack.damage * type.attack.attacksPerSecond * bal.mitigation.base) / (bal.mitigation.base + me.plating);
  // Members die one after another, so on average a bit more than half of them are hitting.
  return incoming * clearTime * 0.6 + me.maxIntegrity * b.persona.retreatAt;
}

/** Worth per second of walking to a camp and clearing it. */
function score(b: Brain, view: PlayerView, camp: CampMemory): number {
  const bal = b.init.balance;
  const type = bal.camps.types[camp.type];
  const me = view.self;
  let worth = type.count * type.credits;
  const data = camp.buff !== null ? bal.buffs[camp.buff] : undefined;
  if (camp.buff !== null && data && data.implemented) {
    let buff = BUFF_WORTH[camp.buff] ?? 40;
    if (camp.buff === "OVERCLOCK" && !me.programs.some((p) => p.maxCharges > 0)) buff = BUFF_WORTH_UNUSED;
    // A buff the bot holds for most of its length already adds little.
    for (const held of me.buffs) {
      if (held.name === camp.buff && held.ticksLeft > 0.5 * data.durationSeconds * b.init.tickRate) buff *= 0.25;
    }
    worth += buff;
  }
  const walk = (dist(me.x, me.y, camp.x, camp.y) * DETOUR) / Math.max(1, me.moveSpeed);
  const clear = (type.count * type.integrity) / myRate(b, view);
  return worth / (walk + clear + 3);
}

/** Only buff camps of the enemy half, only healthy, only with no enemy near. */
function mayInvade(b: Brain, view: PlayerView, camp: CampMemory): boolean {
  const data = camp.buff !== null ? b.init.balance.buffs[camp.buff] : undefined;
  if (!data || !data.implemented) return false;
  const me = view.self;
  if (view.timeSeconds < INVADE_AFTER_SECONDS || me.integrity < me.maxIntegrity * INVADE_SHARE) return false;
  return !view.entities.some((e) => e.kind === "operative" && e.team !== view.team && dist(e.x, e.y, me.x, me.y) <= INVADE_CLEAR);
}

function jungleField(b: Brain, camps: CampMemory[], duty: Duty, view: PlayerView): Command[] {
  const me = view.self;
  for (const camp of camps) {
    const seen = members(view, camp);
    if (seen.length > 0) {
      camp.nextUp = Math.min(camp.nextUp, view.tick);
    } else if (dist(me.x, me.y, camp.x, camp.y) < 4 && view.tick >= camp.nextUp) {
      camp.nextUp = view.tick + camp.respawn;
      // After every few camps the Jungler spends a while on its lane.
      duty.cleared++;
      if (duty.cleared % CAMPS_PER_LANE_VISIT === 0) duty.laneUntil = view.tick + LANE_VISIT_SECONDS * b.init.tickRate;
    }
  }
  if (mechLane(b, view) !== null || view.tick < duty.laneUntil) return laneField(b, view);
  let pick: CampMemory | null = null;
  let pickScore = 0;
  for (const camp of camps) {
    if (view.tick < camp.nextUp || !(camp.own || mayInvade(b, view, camp))) continue;
    const s = score(b, view, camp);
    if (!pick || s > pickScore) {
      pick = camp;
      pickScore = s;
    }
  }
  if (!pick) return laneField(b, view);
  if (!pick.own) {
    // Driven off a camp of the enemy half: leave it alone for a while.
    let enemies = 0;
    let allies = 1;
    for (const e of view.entities) {
      if (e.kind !== "operative" || e.id === me.id || dist(e.x, e.y, me.x, me.y) > 12) continue;
      if (e.team === view.team) allies++;
      else enemies++;
    }
    if (enemies > allies) {
      pick.nextUp = view.tick + INVADE_RETRY_SECONDS * b.init.tickRate;
      return laneField(b, view);
    }
  }
  const seen = members(view, pick);
  if (seen.length === 0) return moveTo(b, view, pick.x, pick.y);
  let target = seen[0];
  let untouched = true;
  for (const e of seen) {
    if (e.integrity < e.maxIntegrity) untouched = false;
    if (e.integrity < target.integrity || (e.integrity === target.integrity && e.id < target.id)) target = e;
  }
  // Do not start a camp that would have to be abandoned half way: heal first.
  if (untouched && me.integrity < integrityNeeded(b, view, pick) && me.integrity < me.maxIntegrity * 0.95) {
    b.mode = "home";
    return moveTo(b, view, b.spawn.x, b.spawn.y);
  }
  return attack(b, view, target);
}

export function createJungler(init: BotInit): Bot {
  const brain = createBrain(init, false);
  brain.jungle = true;
  const ticks = (seconds: number): number => Math.round(seconds * init.tickRate);
  const firstSpawn = ticks(init.balance.camps.firstSpawnSeconds);
  const camps: CampMemory[] = init.map.camps
    .filter((c) => init.balance.camps.types[c.type] !== undefined)
    .map((c) => ({
      type: c.type,
      x: c.x,
      y: c.y,
      buff: c.buff,
      own: c.side === init.team,
      respawn: ticks(init.balance.camps.types[c.type].respawnSeconds ?? init.balance.camps.respawnSeconds),
      nextUp: firstSpawn,
    }));
  const duty: Duty = { cleared: 0, laneUntil: 0 };
  return {
    onWindow(view) {
      if (view.winner !== null) return [];
      // Without camps on the map (Backstreet) the Jungler is a Laner.
      return homeLogic(brain, view) ?? objectiveField(brain, view, "jungle") ?? (camps.length > 0 ? jungleField(brain, camps, duty, view) : laneField(brain, view));
    },
  };
}
