// Limits on sign-in and registration attempts. What is counted lives only in memory and expires: a counter per
// rule and per caller, where the caller is a keyed hash of the network address. The key is random per process and
// never stored, so the counters cannot be turned back into addresses and do not survive a restart.
import { createHmac, randomBytes } from "node:crypto";

export interface LimitRule {
  /** Attempts allowed per window. */
  limit: number;
  windowMs: number;
}

export interface LimitConfig {
  /** New accounts per address. */
  register: LimitRule;
  /** New accounts on the whole server (a brake on mass registration from many addresses). */
  registerGlobal: LimitRule;
  /** Sign-in ceremonies per address. */
  login: LimitRule;
  /** Any account request per address. */
  api: LimitRule;
  /** Name changes per account. */
  rename: LimitRule;
  /** Most counters kept; beyond that the oldest are dropped. */
  maxEntries: number;
}

export const DEFAULT_LIMITS: LimitConfig = {
  register: { limit: 5, windowMs: 3600_000 },
  registerGlobal: { limit: 300, windowMs: 3600_000 },
  login: { limit: 30, windowMs: 300_000 },
  api: { limit: 240, windowMs: 60_000 },
  rename: { limit: 5, windowMs: 3600_000 },
  maxEntries: 100_000,
};

export type LimitName = "register" | "registerGlobal" | "login" | "api" | "rename";

/**
 * What an address is counted as: IPv4 addresses whole, IPv6 addresses by their /64 (one household or one machine
 * usually holds a whole /64), IPv4-mapped IPv6 as IPv4.
 */
export function addressGroup(address: string): string {
  let a = address.trim().toLowerCase();
  if (a.startsWith("::ffff:") && a.includes(".")) a = a.slice(7);
  if (!a.includes(":")) return a;
  const zone = a.indexOf("%");
  if (zone !== -1) a = a.slice(0, zone);
  const [head, tail = ""] = a.split("::");
  const left = head === "" ? [] : head.split(":");
  const right = tail === "" ? [] : tail.split(":");
  const groups = a.includes("::") ? [...left, ...new Array<string>(Math.max(0, 8 - left.length - right.length)).fill("0"), ...right] : left;
  return groups
    .slice(0, 4)
    .map((g) => g.replace(/^0+(?=.)/, ""))
    .join(":");
}

export class RateLimiter {
  private readonly counters = new Map<string, { count: number; resetAt: number }>();
  private readonly secret = randomBytes(32);
  private readonly cfg: LimitConfig;

  constructor(cfg: LimitConfig = DEFAULT_LIMITS) {
    this.cfg = cfg;
  }

  /** The key a caller is counted under. Not reversible, not stable across restarts. */
  callerKey(address: string): string {
    return createHmac("sha256", this.secret).update(addressGroup(address)).digest("base64url").slice(0, 22);
  }

  /** Counts one attempt. False means the limit is reached. `retryAfterMs` says when the window ends. */
  take(rule: LimitName, caller: string, now: number): { ok: boolean; retryAfterMs: number } {
    const r = this.cfg[rule];
    const key = `${rule}|${caller}`;
    let c = this.counters.get(key);
    if (!c || c.resetAt <= now) {
      if (this.counters.size >= this.cfg.maxEntries) this.sweep(now, true);
      c = { count: 0, resetAt: now + r.windowMs };
      this.counters.delete(key);
      this.counters.set(key, c);
    }
    if (c.count >= r.limit) return { ok: false, retryAfterMs: c.resetAt - now };
    c.count++;
    return { ok: true, retryAfterMs: 0 };
  }

  /** Gives an attempt back (a registration that was started but could not be finished through no fault of the caller). */
  refund(rule: LimitName, caller: string): void {
    const c = this.counters.get(`${rule}|${caller}`);
    if (c && c.count > 0) c.count--;
  }

  sweep(now: number, force = false): void {
    for (const [key, c] of this.counters) if (c.resetAt <= now) this.counters.delete(key);
    if (force) {
      // Still full of live counters: drop the oldest tenth rather than grow without bound.
      let drop = Math.ceil(this.cfg.maxEntries / 10);
      for (const key of this.counters.keys()) {
        if (drop-- <= 0) break;
        this.counters.delete(key);
      }
    }
  }

  get size(): number {
    return this.counters.size;
  }
}
