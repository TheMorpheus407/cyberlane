// Effect voice pool with reserved high-priority slots, group-level caps/gaps and per-target burst merging (pure).

export interface PoolRule {
  /** Copies of this sound id playing at once. */
  max: number;
  /** Least time between two starts of this sound id, ms. */
  gapMs: number;
  /** Optional shared cap/gap group (e.g. drone_hit_metal_01..03 sharing one wave cap). */
  capGroup?: string;
  groupMax?: number;
  groupGapMs?: number;
  /** Enforce `groupGapMs` even when priority >= RESERVED_PRIORITY (rate-limits incoming-damage bursts). */
  strictGap?: boolean;
}

export interface PoolVoice {
  key: number;
  id: string;
  capGroup: string | null;
  priority: number;
  start: number;
  end: number;
}

export type PoolDecision =
  | { play: true; steal: PoolVoice | null }
  | { play: false; reason: "cap" | "gap" | "groupCap" | "groupGap" | "target" | "full" };

/** Priority threshold that can use the reserved threat/protected slots of the pool. */
export const RESERVED_PRIORITY = 8;
/** Minimum window (ms) before the same sound group triggers again on the exact same target entity. */
export const TARGET_MERGE_MS = 85;

/**
 * Decides which effects play when simultaneous events exceed pool capacity.
 * Reserves `reserved` slots (default 4 when size >= 8) exclusively for priority >= RESERVED_PRIORITY
 * so critical alerts and private confirmations can never be starved by routine combat noise.
 */
export class VoicePool {
  readonly size: number;
  readonly reserved: number;
  private readonly voices: PoolVoice[] = [];
  private readonly lastStart = new Map<string, number>();
  private readonly lastGroupStart = new Map<string, number>();
  private readonly lastTargetStart = new Map<string, number>();
  private nextKey = 1;
  readonly stats = {
    played: 0,
    stolen: 0,
    droppedFull: 0,
    droppedCap: 0,
    droppedGap: 0,
    droppedGroup: 0,
    droppedTarget: 0,
  };

  constructor(size: number, reserved?: number) {
    this.size = size;
    this.reserved = reserved ?? (size >= 8 ? 4 : 0);
  }

  private prune(now: number): void {
    for (let i = this.voices.length - 1; i >= 0; i--) {
      if (this.voices[i].end <= now) this.voices.splice(i, 1);
    }
  }

  /** Decides on a new effect; when it plays, `start` must follow (with any stolen voice stopped). */
  decide(now: number, id: string, priority: number, rule: PoolRule, targetKey?: string): PoolDecision {
    this.prune(now);
    const last = this.lastStart.get(id);
    if (last !== undefined && (now - last) * 1000 < rule.gapMs) {
      this.stats.droppedGap++;
      return { play: false, reason: "gap" };
    }
    const grp = rule.capGroup ?? null;
    if (grp && rule.groupGapMs && (priority < RESERVED_PRIORITY || rule.strictGap)) {
      const glast = this.lastGroupStart.get(grp);
      if (glast !== undefined && (now - glast) * 1000 < rule.groupGapMs) {
        this.stats.droppedGroup++;
        return { play: false, reason: "groupGap" };
      }
    }
    if (targetKey && priority < RESERVED_PRIORITY) {
      const tlast = this.lastTargetStart.get(targetKey);
      if (tlast !== undefined && (now - tlast) * 1000 < TARGET_MERGE_MS) {
        this.stats.droppedTarget++;
        return { play: false, reason: "target" };
      }
    }
    // Check shared group concurrency cap first (e.g. max 2 drone metal hits across all 3 variants).
    if (grp && rule.groupMax) {
      const sameGrp = this.voices.filter((v) => v.capGroup === grp);
      if (sameGrp.length >= rule.groupMax) {
        const oldest = sameGrp.reduce((a, b) => (b.start < a.start ? b : a));
        if (oldest.priority > priority) {
          this.stats.droppedGroup++;
          return { play: false, reason: "groupCap" };
        }
        return { play: true, steal: oldest };
      }
    }
    // Per-sound copy cap.
    const same = this.voices.filter((v) => v.id === id);
    if (same.length >= rule.max) {
      const oldest = same.reduce((a, b) => (b.start < a.start ? b : a));
      if (oldest.priority > priority) {
        this.stats.droppedCap++;
        return { play: false, reason: "cap" };
      }
      return { play: true, steal: oldest };
    }
    // Routine sounds only use `size - reserved` slots so high-priority threats always have headroom.
    const cap = priority >= RESERVED_PRIORITY ? this.size : Math.max(1, this.size - this.reserved);
    const poolSlice = priority >= RESERVED_PRIORITY ? this.voices : this.voices.filter((v) => v.priority < RESERVED_PRIORITY);
    if (this.voices.length < this.size && poolSlice.length < cap) {
      return { play: true, steal: null };
    }
    const candidates = priority >= RESERVED_PRIORITY ? this.voices : poolSlice;
    let victim: PoolVoice | null = null;
    for (const v of candidates) {
      if (!victim || v.priority < victim.priority || (v.priority === victim.priority && v.start < victim.start)) {
        victim = v;
      }
    }
    if (!victim || victim.priority > priority) {
      this.stats.droppedFull++;
      return { play: false, reason: "full" };
    }
    return { play: true, steal: victim };
  }

  /** Registers a started effect (after `decide` returned play: true). Returns its voice key. */
  start(
    now: number,
    id: string,
    priority: number,
    seconds: number,
    steal: PoolVoice | null,
    capGroup: string | null = null,
    targetKey?: string,
  ): number {
    if (steal) {
      const i = this.voices.indexOf(steal);
      if (i >= 0) this.voices.splice(i, 1);
      this.stats.stolen++;
    }
    const key = this.nextKey++;
    this.voices.push({ key, id, capGroup, priority, start: now, end: now + seconds });
    this.lastStart.set(id, now);
    if (capGroup) this.lastGroupStart.set(capGroup, now);
    if (targetKey) {
      this.lastTargetStart.set(targetKey, now);
      if (this.lastTargetStart.size > 160) this.lastTargetStart.delete(this.lastTargetStart.keys().next().value as string);
    }
    this.stats.played++;
    return key;
  }

  playing(now: number): PoolVoice[] {
    this.prune(now);
    return this.voices.slice();
  }

  clear(): void {
    this.voices.length = 0;
  }
}
