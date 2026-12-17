// Which clips, light level and light powers a structure model shows, from the public state the view carries
// (status, vulnerable, the Integrity last seen, the Gate's return tick) and the attack events at render time. Pure,
// tested in test/structureDirector.test.ts. The rules are the state table of art/models/structures_table.json
// (how a state is shown):
//
// - Integrity is `level` on the sequenced lights (the Node's mast segments, the Gate's dial, the Core's plinth bands);
// - below the table's threshold (50 %) the `damaged` clip plays once and holds: plates come off;
// - Node and Core destroyed: every other clip stops, `destroyed` plays once, the lights fade between 10 % and 45 %;
// - Gate down: `shutdown` plays once (lights off over its first 70 %), the dial shows the recharge times the Integrity
//   the Gate returns with and pulses (0.55 +- 0.45 at 0.8 Hz); back online: the plates are back, `reboot` plays once
//   (lights on over its second half), then idle;
// - Core protected: petals closed, data core at 12 %; vulnerable: `open` plays once, the data core comes up to full
//   power over the clip; protected again: `close`, back to 12 %;
// - an attack: the `attack` clip with its shot (`hit`) at the moment the shot leaves (the event). While the structure
//   keeps a target, the next attack is expected one attack period later and its clip starts early enough for its
//   `hit` to meet it; without a target nothing is anticipated.

export type StructureKind = "node" | "gate" | "core";

export interface ClipSpec {
  duration: number;
  loop: boolean;
  hit?: number;
}

export interface StructureSpec {
  kind: StructureKind;
  clips: Record<string, ClipSpec>;
  /** Integrity fraction below which the damaged state shows (the table's 50 %). */
  damagedBelow: number;
}

export interface StructureInput {
  /** Render clock, seconds. */
  now: number;
  status: "up" | "down" | "destroyed";
  vulnerable: boolean;
  /** Integrity last seen, 0..1. */
  integrity: number;
  /** Gate down: recharge progress 0..1; else null. */
  recharge: number | null;
  /** Integrity fraction a Gate returns with. */
  returnLevel: number;
  /** The structure has a target right now (the view shows it). */
  hasTarget: boolean;
}

export interface ClipLayer {
  weight?: number;
  clip: string;
  time: number;
}

export interface StructurePose {
  layers: ClipLayer[];
  level: number;
  ledPower: number;
  seqPower: number;
  corePower: number;
  /** A readable name of the state (debugging, smoke report). */
  state: string;
}

/** Power of the Core's data core while it is protected. */
export const CORE_DIM = 0.12;

function smoothstep(x: number, a: number, b: number): number {
  if (b === a) return x < a ? 0 : 1;
  const t = Math.max(0, Math.min(1, (x - a) / (b - a)));
  return t * t * (3 - 2 * t);
}

/** The damaged threshold of the table's state text ("... below 50 %"), else 50 %. */
export function damagedThreshold(stateText: string | undefined): number {
  const m = /below\s+(\d+(?:\.\d+)?)\s*%/.exec(stateText ?? "");
  return m ? Number(m[1]) / 100 : 0.5;
}

export class StructureDirector {
  private readonly spec: StructureSpec;
  private damagedAt: number | null = null;
  private destroyedAt: number | null = null;
  private downAt: number | null = null;
  private upAt: number | null = null;
  private openAt: number | null = null;
  private closeAt: number | null = null;
  private attackStart: number | null = null;
  private expectedStart: number | null = null;
  private started = false;
  private lastStatus: StructureInput["status"] = "up";
  private lastVulnerable = false;

  constructor(spec: StructureSpec) {
    this.spec = spec;
  }

  private clip(name: string): ClipSpec | undefined {
    return this.spec.clips[name];
  }

  private dur(name: string): number {
    return this.clip(name)?.duration ?? 0;
  }

  /** The shot leaves now (attack event at render time). `period`: seconds between two attacks of this structure. */
  attack(now: number, period: number): void {
    const hit = this.clip("attack")?.hit ?? 0;
    // A clip started in anticipation keeps going if its shot falls on this event; otherwise the shot starts the clip.
    const anticipated = this.attackStart !== null && Math.abs(this.attackStart + hit - now) < 0.15;
    if (!anticipated) this.attackStart = now - hit;
    this.expectedStart = period > 0 ? now + period - hit : null;
  }

  update(f: StructureInput): StructurePose {
    const now = f.now;
    const k = this.spec.kind;
    const first = !this.started;
    this.started = true;
    // Joining a state that began before we saw it: show its end pose at once.
    const since = (long: boolean): number => (first && long ? now - 1000 : now);
    if (f.status === "destroyed" && this.destroyedAt === null) this.destroyedAt = since(true);
    if (f.status === "down" && this.lastStatus !== "down") {
      this.downAt = first ? now - 1000 : now;
      this.upAt = null;
    }
    if (f.status === "up" && this.lastStatus === "down") {
      this.upAt = now;
      this.downAt = null;
      this.damagedAt = null;
    }
    const damaged = f.status !== "destroyed" && f.integrity < this.spec.damagedBelow && f.status === "up";
    if (damaged && this.damagedAt === null) this.damagedAt = first ? now - 1000 : now;
    if (!damaged && f.status === "up") this.damagedAt = null;
    if (k === "core" && f.status !== "destroyed") {
      if (f.vulnerable && (!this.lastVulnerable || first)) {
        this.openAt = first ? now - 1000 : now;
        this.closeAt = null;
      }
      if (!f.vulnerable && this.lastVulnerable && !first) {
        this.closeAt = now;
        this.openAt = null;
      }
    }
    this.lastStatus = f.status;
    this.lastVulnerable = f.vulnerable;

    const end = (name: string): number => Math.max(0, this.dur(name) - 1e-4);
    const clamp = (name: string, t: number): number => Math.max(0, Math.min(end(name), t));

    // Destroyed: only the destroyed clip.
    if (this.destroyedAt !== null && k !== "gate") {
      const t = now - this.destroyedAt;
      const d = this.dur("destroyed");
      const led = 1 - smoothstep(t, d * 0.1, d * 0.45);
      return { layers: [{ clip: "destroyed", time: clamp("destroyed", t) }], level: 0, ledPower: led, seqPower: led, corePower: led, state: "destroyed" };
    }

    const layers: ClipLayer[] = [];
    let level = f.integrity;
    let ledPower = 1;
    let seqPower = 1;
    let corePower = 1;
    let state = damaged ? "damaged" : "intact";

    // Gate down and its return.
    if (k === "gate" && this.downAt !== null) {
      const u = now - this.downAt;
      const sd = this.dur("shutdown");
      layers.push({ clip: "shutdown", time: clamp("shutdown", u) }, { clip: "damaged", time: end("damaged") });
      ledPower = 1 - smoothstep(u, 0.1, sd * 0.7);
      seqPower = u < sd ? ledPower : 0.55 + 0.45 * Math.sin(now * 2 * Math.PI * 0.8);
      level = Math.max(0, Math.min(1, f.recharge ?? 0)) * f.returnLevel;
      this.attackStart = null;
      this.expectedStart = null;
      return { layers, level, ledPower, seqPower, corePower, state: u < sd ? "down" : "recharging" };
    }
    let rebooting = false;
    if (k === "gate" && this.upAt !== null) {
      const r = now - this.upAt;
      const rd = this.dur("reboot");
      if (r < rd) {
        rebooting = true;
        layers.push({ clip: "reboot", time: clamp("reboot", r) });
        ledPower = smoothstep(r, rd * 0.5, rd);
        state = "back online";
      } else {
        this.upAt = null;
      }
    }

    // Function layer: attack or idle (not while rebooting).
    if (!rebooting) {
      // The next attack's wind-up replaces the end of the last one.
      if (this.expectedStart !== null && f.hasTarget && now >= this.expectedStart && now < this.expectedStart + 0.5 && (this.attackStart === null || this.attackStart < this.expectedStart)) {
        this.attackStart = this.expectedStart;
      }
      if (!f.hasTarget && this.expectedStart !== null && now > this.expectedStart) this.expectedStart = null;
      const ad = this.dur("attack");
      if (this.attackStart !== null && now - this.attackStart >= ad) this.attackStart = null;
      if (this.attackStart !== null && now >= this.attackStart) layers.push({ clip: "attack", time: clamp("attack", now - this.attackStart) });
      else layers.push({ clip: "idle", time: this.dur("idle") > 0 ? now % this.dur("idle") : 0 });
    }
    if (this.damagedAt !== null) layers.push({ clip: "damaged", time: clamp("damaged", now - this.damagedAt), weight: smoothstep(now - this.damagedAt, 0, 0.22) });

    if (k === "core") {
      if (this.openAt !== null) {
        const t = now - this.openAt;
        layers.push({ clip: "open", time: clamp("open", t) });
        corePower = CORE_DIM + (1 - CORE_DIM) * smoothstep(t, 0.2, this.dur("open"));
        state = damaged ? "vulnerable, damaged" : "vulnerable";
      } else if (this.closeAt !== null) {
        const t = now - this.closeAt;
        layers.push({ clip: "close", time: clamp("close", t) });
        corePower = 1 - (1 - CORE_DIM) * smoothstep(t, 0, this.dur("close"));
        state = damaged ? "protected, damaged" : "protected";
      } else {
        corePower = CORE_DIM;
        state = damaged ? "protected, damaged" : "protected";
      }
    }
    return { layers, level, ledPower, seqPower, corePower, state };
  }
}
