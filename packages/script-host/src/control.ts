// Automation levels, assistance switches, the master pause and the priority of the hand (spec v3 section 5,
// spec v2 section 50). This is the part of the host a client's interface talks to.
//
// The rules decided here, where the specification leaves room:
// - A command belongs to one domain: movement (move, stop, attackMove), attack (attack, also on own Drones),
//   programs (cast, cancel), shop (quote, commit) or comms (ping, say).
// - The level of the locked package decides which domains exist for the script at all. "base" has the shop,
//   "noMovement" everything but movement, "full" everything.
// - At "noMovement" an attack is passed on only if the target is in attack range right now: the rules core
//   makes an attacker walk up to a target that is out of range, and that would be the script moving the
//   Operative. (It cannot stop a chase that starts later; see the README, "What the core lacks".)
// - A manual movement, attack or Program command takes priority for one second in that control only.
// - A switch that is off drops the script's commands of that domain. The master pause stops the script from
//   being run at all; it sees the next window after the pause as if nothing had been missed.
import type { AutomationLevel } from "./package.ts";

export type Domain = "movement" | "attack" | "programs" | "shop" | "comms";
/** The domains a player can switch off one by one. Communication follows the master pause only. */
export type SwitchDomain = "movement" | "attack" | "programs" | "shop";

export const SWITCH_DOMAINS: SwitchDomain[] = ["movement", "attack", "programs", "shop"];

const COMMAND_DOMAIN: Record<string, Domain> = {
  move: "movement",
  stop: "movement",
  attackMove: "movement",
  attack: "attack",
  cast: "programs",
  cancel: "programs",
  quote: "shop",
  commit: "shop",
  ping: "comms",
  say: "comms",
};

const LEVEL_DOMAINS: Record<AutomationLevel, Record<Domain, boolean>> = {
  base: { movement: false, attack: false, programs: false, shop: true, comms: false },
  noMovement: { movement: false, attack: true, programs: true, shop: true, comms: true },
  full: { movement: true, attack: true, programs: true, shop: true, comms: true },
};

const LEVEL_RANK: Record<AutomationLevel, number> = { base: 1, noMovement: 2, full: 3 };

/** The domain of a command type, or null for a type this host does not know. */
export function domainOf(type: string): Domain | null {
  return COMMAND_DOMAIN[type] ?? null;
}

export function levelAllows(level: AutomationLevel, domain: Domain): boolean {
  return LEVEL_DOMAINS[level][domain];
}

/**
 * The highest script level a mode permits, from the `automation` entry of content/modes.json: "human" permits
 * no script, "base" and "noMovement" permit up to that level, anything else ("scripted", "full") permits all.
 */
export function modeLevel(automation: string | undefined): AutomationLevel | null {
  if (automation === "human") return null;
  if (automation === "base" || automation === "noMovement") return automation;
  return "full";
}

export function levelWithin(level: AutomationLevel, allowed: AutomationLevel | null): boolean {
  return allowed !== null && LEVEL_RANK[level] <= LEVEL_RANK[allowed];
}

/** Why a command of the script was not passed on. */
export type BlockReason = "level" | "switch" | "hand" | "paused" | "malformed" | "wouldMove" | "tooMany";

/** What the gate needs to know about the moment: the tick, and the own Operative as the view shows it. */
export interface GateView {
  tick: number;
  self: { x: number; y: number; attackRange: number; casting: { program: string } | null };
  /** Looks up a unit or structure by handle. */
  find(handle: number): { x: number; y: number; radius: number } | undefined;
  /** True if the equipped Program with this id moves or relocates the Operative (mob.* displacement/teleport). */
  isMobility?(programId: string): boolean;
  /** True if the equipped Program with this id is a channel or has a cast wind-up that movement/attacks would abort. */
  isChannelOrWindup?(programId: string): boolean;
}

export interface ControlSnapshot {
  level: AutomationLevel;
  paused: boolean;
  /** Which domains the level permits. */
  domains: Record<Domain, boolean>;
  switches: Record<SwitchDomain, boolean>;
  /** Per domain: the tick until which the hand has priority (exclusive); 0 if it has none. */
  hand: Record<SwitchDomain, number>;
  handPrograms: Record<string, number>;
}

export type HandCommand = { type: string; program?: string };

export class HandPriority {
  private movement = 0;
  private attack = 0;
  private shop = 0;
  private pendingCast?: { program: string; until: number };
  private activeCast?: { program: string; startedAt: number; seenInView: boolean };
  private readonly programs = new Map<string, number>();
  private readonly tickRate: number;
  private readonly windowTicks: number;

  constructor(tickRate: number, windowTicks: number) {
    this.tickRate = tickRate;
    this.windowTicks = windowTicks;
  }

  take(command: HandCommand, tick: number): boolean {
    const until = tick + this.tickRate;
    const domain = domainOf(command.type);
    if (domain === "movement") this.movement = until;
    else if (domain === "attack") this.attack = until;
    else if (domain === "shop") this.shop = until;
    else if (domain === "programs" && command.program !== undefined) {
      this.programs.set(command.program, until);
      if (command.type === "cast") {
        this.pendingCast = { program: command.program, until: tick + 2 * this.windowTicks };
        this.activeCast = { program: command.program, startedAt: tick, seenInView: false };
      }
    } else return false;
    return true;
  }

  advance(tick: number, castingProgram?: string): void {
    for (const [id, until] of this.programs) if (until <= tick) this.programs.delete(id);
    if (this.pendingCast && this.pendingCast.until <= tick) this.pendingCast = undefined;
    if (this.activeCast) {
      if (castingProgram !== undefined && castingProgram === this.activeCast.program) {
        this.activeCast.seenInView = true;
      } else if (this.activeCast.seenInView || tick >= this.activeCast.startedAt + 2 * this.windowTicks) {
        this.activeCast = undefined;
      }
    }
  }

  /** True while a manually started cast or channel is actively casting/channeling (or in-flight for a channel/wind-up). */
  hasActiveManualCast(tick: number, castingProgram?: string, isChannelOrWindup?: (id: string) => boolean): boolean {
    if (!this.activeCast) return false;
    if (castingProgram !== undefined && castingProgram === this.activeCast.program) return true;
    if (!this.activeCast.seenInView && tick < this.activeCast.startedAt + 2 * this.windowTicks && isChannelOrWindup?.(this.activeCast.program) === true) {
      return true;
    }
    return false;
  }

  hasPriority(command: HandCommand, tick: number, casting?: string, isChannelOrWindup?: (id: string) => boolean): boolean {
    const domain = domainOf(command.type);
    if (this.hasActiveManualCast(tick, casting, isChannelOrWindup)) {
      // Never let a script abort an active manual cast or channel via move, stop, attackMove, attack, or cancel.
      if (domain === "movement" || domain === "attack" || command.type === "cancel") return true;
    }
    if (domain === "movement") return tick < this.movement;
    if (domain === "attack") return tick < this.attack;
    if (domain === "shop") return tick < this.shop;
    const pending = this.pendingCast && tick < this.pendingCast.until ? this.pendingCast.program : undefined;
    const program = command.type === "cancel" ? casting ?? pending : command.program;
    return domain === "programs" && program !== undefined && tick < (this.programs.get(program) ?? 0);
  }

  snapshot(): ControlSnapshot["hand"] {
    return { movement: this.movement, attack: this.attack, programs: Math.max(0, ...this.programs.values()), shop: this.shop };
  }

  programSnapshot(): ControlSnapshot["handPrograms"] {
    return Object.fromEntries(this.programs);
  }
}

export class Control {
  readonly level: AutomationLevel;
  private paused = false;
  private switches: Record<SwitchDomain, boolean> = { movement: true, attack: true, programs: true, shop: true };
  private readonly hand: HandPriority;

  constructor(level: AutomationLevel, tickRate: number, windowTicks: number) {
    this.level = level;
    this.hand = new HandPriority(tickRate, windowTicks);
  }

  setPaused(paused: boolean): void {
    this.paused = paused;
  }

  isPaused(): boolean {
    return this.paused;
  }

  setSwitch(domain: SwitchDomain, on: boolean): void {
    if (!SWITCH_DOMAINS.includes(domain)) throw new Error(`unknown assistance switch "${String(domain)}"`);
    this.switches[domain] = on;
  }

  noteManual(command: HandCommand, tick: number): void {
    this.hand.take(command, tick);
  }

  observe(view: GateView): void {
    this.hand.advance(view.tick, view.self.casting?.program);
  }

  snapshot(): ControlSnapshot {
    return {
      level: this.level,
      paused: this.paused,
      domains: { ...LEVEL_DOMAINS[this.level] },
      switches: { ...this.switches },
      hand: this.hand.snapshot(),
      handPrograms: this.hand.programSnapshot(),
    };
  }

  /** Null if the command may pass, otherwise the reason it is held back. */
  gate(command: HandCommand & { target?: unknown }, view: GateView): BlockReason | null {
    const domain = domainOf(command.type);
    if (domain === null) return "malformed";
    if (this.paused) return "paused";
    if (!LEVEL_DOMAINS[this.level][domain]) return "level";
    if (domain !== "comms") {
      if (!this.switches[domain]) return "switch";
      if (this.hand.hasPriority(command, view.tick, view.self.casting?.program, view.isChannelOrWindup)) return "hand";
    }
    const moveHeldByHand = this.hand.hasPriority({ type: "move" }, view.tick, view.self.casting?.program, view.isChannelOrWindup);
    if (command.type === "cast" && command.program !== undefined && view.isMobility?.(command.program) === true) {
      if (this.level === "noMovement") return "wouldMove";
      if (moveHeldByHand) return "hand";
    }
    if (command.type === "attack" && (this.level === "noMovement" || moveHeldByHand)) {
      const target = typeof command.target === "number" ? view.find(command.target) : undefined;
      if (!target) return this.level === "noMovement" ? "wouldMove" : "hand";
      const dx = target.x - view.self.x;
      const dy = target.y - view.self.y;
      if (Math.sqrt(dx * dx + dy * dy) - target.radius > view.self.attackRange) {
        return this.level === "noMovement" ? "wouldMove" : "hand";
      }
    }
    return null;
  }
}
