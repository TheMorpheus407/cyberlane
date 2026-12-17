// What every default bot carries: its persona, its memory, and the helpers that turn decisions into commands.
// Everything is decided from the filtered player view and this memory; a bot never sees the world itself.
import type { Command, EntityView, PlayerView, Point, Preview, Prng, StructureView } from "@cyberlane/sim";
import { DEFAULT_PRICING, createPreview, createPrng } from "@cyberlane/sim";
import type { Step } from "./shop.ts";
import type { BotInit } from "./api.ts";
import type { LaneLine } from "./geometry.ts";
import { dist, laneLine } from "./geometry.ts";

export interface Persona {
  /** Fraction of Integrity below which the bot walks home. */
  retreatAt: number;
  /** Fraction of Integrity at which it leaves the base again. */
  returnAt: number;
  /** Metres it keeps behind its front Drone. */
  standoff: number;
  /** Above 1 it takes even fights, below 1 it wants an edge. */
  aggression: number;
  /** Credits that make it walk home to shop. */
  shopAt: number;
  /** Augment ids bought in this order, cyclically. */
  plan: string[];
  /** Finishes its own low Drones so that the enemy gets less for them. */
  deny: boolean;
}

export interface Brain {
  init: BotInit;
  persona: Persona;
  prng: Prng;
  // The lane the bot is playing right now, its assigned lane, and all lanes of the map by id.
  line: LaneLine;
  homeLane: string;
  lines: Record<string, LaneLine>;
  spawn: Point;
  mode: "field" | "home";
  lastKey: string;
  lastWindow: number;
  /** Sideways offset on the lane, so that bots of one lane do not stand on one spot. */
  lateral: number;
  // True while the bot is attacking a structure and accepts its fire.
  sieging: boolean;
  // Handle of the last enemy Operative that hit the bot, and when.
  attackerId: number;
  attackedTick: number;
  // Per seat: tick until which that player is dead, as far as the public kill feed tells.
  downUntil: number[];
  /** The public price function, for planning purchases. */
  preview: Preview;
  /** Purchases the bot makes first, in order (Programs and Augments); the persona's plan follows. */
  opening: Step[];
  /** Shopping memory: the cost of the next step per build revision, and what happened to the last commit. */
  shop: { revision: number; next: number; unbound: boolean; sentWindow: number; freshUntil?: number };
  /** Where enemy Operatives were seen last, by handle, to lead shots. */
  seen: Record<number, { x: number; y: number; tick: number; vx: number; vy: number }>;
  /** Tick of the bot's last cast, so that it does not send two casts for one decision. */
  castTick: number;
  /** Id of the Program that takes the bot home (an Uplink), or null. */
  uplink: string | null;
  /** What enemy zones do, by owner seat, Program and build size: read once from the public build (dodge.ts). */
  zoneThreat: Record<string, { damage: number; holds: boolean; operatives: boolean }>;
  /** Steps out of everything, whatever it would cost to stay: the reference model of the price function. */
  dodgeAll: boolean;
  /** M5: what the bot remembers about the neutral objectives (objectives.ts), and whether it plays the jungle. */
  objectives: ObjectiveMemory;
  jungle: boolean;
}

/** Memory of objectives.ts. */
export interface ObjectiveMemory {
  /** Tick before which the Relay is not tried again, and before which the Wrecker is not. */
  retry: number;
  block: number;
  /** Tick until which a call for the Wrecker stands (0: none), and until which the group waits for its members. */
  commit: number;
  gather: number;
  /** The lane of the last Wrecker's mech and the tick until which the jungler plays it. */
  mech: { lane: string; until: number } | null;
}

const PLANS: string[][] = [
  ["weapon", "integrity", "weapon", "fireRate", "plating"],
  ["weapon", "weapon", "fireRate", "integrity", "plating"],
  ["integrity", "weapon", "plating", "weapon", "fireRate", "mobility"],
];

/**
 * Id of the Uplink every Operative holds without buying it (content/balance.json, `innateUplink`), or null if
 * that switch is off: then a bot goes home by Uplink only if its build buys one.
 */
export function innateUplink(init: BotInit): string | null {
  const data = init.balance.innateUplink;
  if (data === undefined || !data.enabled) return null;
  const id = (data.definition as { id?: unknown }).id;
  return typeof id === "string" ? id : null;
}

export function createBrain(init: BotInit, deny: boolean, opening: Step[] = [], plans: string[][] = PLANS): Brain {
  // The bot's own random stream: match seed and seat. It only shapes the persona; play itself is deterministic.
  const prng = createPrng((init.seed * 7919 + init.seat * 104729 + 17) >>> 0);
  const base = init.map.bases.find((b) => b.team === init.team);
  if (!base) throw new Error("map has no base for team " + init.team);
  const persona: Persona = {
    retreatAt: 0.25 + prng.next() * 0.15,
    returnAt: 0.9,
    standoff: 3 + prng.next() * 2,
    aggression: 1 + prng.next() * 0.3,
    shopAt: 1200 + prng.int(5) * 150,
    plan: plans[prng.int(plans.length)],
    deny,
  };
  const lines: Record<string, LaneLine> = {};
  for (const lane of init.map.lanes) lines[lane.id] = laneLine(init.map, lane.id, init.team);
  const home = lines[init.lane] ?? laneLine(init.map, init.lane, init.team);
  return {
    init,
    persona,
    prng,
    line: home,
    homeLane: home.id,
    lines,
    spawn: base.spawns[init.slot] ?? base.spawns[0],
    mode: "field",
    lastKey: "",
    lastWindow: -100,
    // Mirrored for team B, so that both teams' bots stand on the same side of the lane as seen on the map.
    lateral: (init.team === "A" ? 1 : -1) * (init.slot % 2 === 0 ? 1 : -1) * (1 + (init.slot >> 1)) * 1.2,
    sieging: false,
    attackerId: 0,
    attackedTick: -1000,
    downUntil: new Array<number>(init.teamSize * 2).fill(0),
    preview: createPreview(init.balance, init.pricing ?? DEFAULT_PRICING, init.windowTicks, init.teamSize),
    // Where every Operative holds an Uplink from the start, nobody buys one: the step is taken out of the order.
    opening: opening.filter((s) => !("program" in s && !("replace" in s) && s.program.id === innateUplink(init))),
    shop: { revision: -1, next: Infinity, unbound: false, sentWindow: -10 },
    seen: {},
    castTick: -100,
    uplink: innateUplink(init),
    zoneThreat: {},
    dodgeAll: false,
    objectives: { retry: 0, block: 0, commit: 0, gather: 0, mech: null },
    jungle: false,
  };
}

// ---- commands ---------------------------------------------------------------------------------------------------

/** Sends a command unless the same one was just sent or is visibly still in effect. Keeps the log small. */
export function issue(b: Brain, view: PlayerView, cmd: Command): Command[] {
  let key: string;
  if (cmd.type === "move") key = `m:${Math.round(cmd.x)}:${Math.round(cmd.y)}`;
  else if (cmd.type === "attack") key = `a:${cmd.target}:${cmd.allowOwn === true ? 1 : 0}`;
  else key = cmd.type;
  if (key === b.lastKey) {
    if (view.window - b.lastWindow <= 2) return [];
    const self = view.self;
    if (cmd.type === "attack" && self.order === "attack" && self.targetId === cmd.target) return [];
    if (cmd.type === "move" && self.order === "move") return [];
    if (cmd.type === "stop" && self.order === "none") return [];
  }
  b.lastKey = key;
  b.lastWindow = view.window;
  return [cmd];
}

export function moveTo(b: Brain, view: PlayerView, x: number, y: number): Command[] {
  if (dist(view.self.x, view.self.y, x, y) < 0.7) {
    return view.self.order === "none" ? [] : issue(b, view, { type: "stop" });
  }
  return issue(b, view, { type: "move", x, y });
}

export function attack(b: Brain, view: PlayerView, target: EntityView | StructureView, allowOwn = false): Command[] {
  return issue(b, view, allowOwn ? { type: "attack", target: target.id, allowOwn: true } : { type: "attack", target: target.id });
}

// ---- memory ----------------------------------------------------------------------------------------------------

// Reads the events of the window into the bot's memory: who shot at it, and who died when.
export function observe(b: Brain, view: PlayerView): void {
  const r = b.init.balance.respawn;
  for (const ev of view.events) {
    // Whoever hurts the bot is its attacker, by basic attack or by Program. (Until the league's search, only
    // basic attacks counted, and a bot stood still under targeted Programs cast from beyond its attack range.)
    const byOperative = ev.type === "damage" && (ev.sourceKind === "basicAttack" || ev.sourceKind === "program" || ev.sourceKind === "daemon" || ev.sourceKind === "dot");
    if (ev.type === "damage" && byOperative && ev.target === view.self.id && ev.attacker !== null) {
      b.attackerId = ev.attacker;
      b.attackedTick = ev.tick;
    } else if (ev.type === "kill") {
      // The respawn delay follows from published numbers and the time of death.
      const minutes = Math.floor(ev.tick / (60 * b.init.tickRate));
      const delay = Math.min(r.maxSeconds, r.baseSeconds + r.perMinuteSeconds * minutes);
      b.downUntil[ev.victimSeat] = ev.tick + Math.round(delay * b.init.tickRate);
    }
  }
}

// Number of enemy Operatives that are alive right now, from the kill feed.
export function enemiesAlive(b: Brain, view: PlayerView): number {
  let n = 0;
  for (const p of view.players) {
    if (p.team !== b.init.team && view.tick >= b.downUntil[p.seat]) n++;
  }
  return n;
}
