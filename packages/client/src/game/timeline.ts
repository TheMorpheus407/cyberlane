// Server time on the client, the buffer of received views, and interpolation.
//
// The server tick "now" is estimated from view arrivals: a view for tick T arrives at the earliest when the
// server reached T, so the client keeps the largest offset seen (local clock to server tick) and lets it creep
// back slowly to follow clock drift. Everything except the own Operative is drawn `delay` ticks in the past
// (1.5 windows), between the two views around that time.
import type { EntityView, PlayerView } from "@cyberlane/protocol";
import { contactIntegrity } from "./contactIntegrity.ts";

export interface Interpolated {
  /** Earlier and later view around the render time; `b` is null past the newest view. */
  a: PlayerView;
  b: PlayerView | null;
  /** 0..1 between a and b. */
  f: number;
}

const KEEP_TICKS = 150;

export class Timeline {
  readonly tickRate: number;
  readonly windowTicks: number;
  readonly delay: number;
  readonly views: PlayerView[] = [];
  private offset: number | null = null;
  private lastSampleMs = 0;

  constructor(tickRate: number, windowTicks: number) {
    this.tickRate = tickRate;
    this.windowTicks = windowTicks;
    this.delay = windowTicks * 1.5;
  }

  private localTicks(ms: number): number {
    return (ms * this.tickRate) / 1000;
  }

  push(view: PlayerView, arrivalMs: number): void {
    const last = this.views[this.views.length - 1];
    if (last && view.tick <= last.tick) {
      // A reconnect can repeat a tick; the newer message wins.
      if (view.tick === last.tick) this.views[this.views.length - 1] = view;
      return;
    }
    this.views.push(view);
    while (this.views.length > 2 && this.views[1].tick < view.tick - KEEP_TICKS) this.views.shift();
    const sample = view.tick - this.localTicks(arrivalMs);
    if (this.offset === null || sample > this.offset || sample < this.offset - 3 * this.windowTicks) {
      // Forward at once; a large backward step (server restarted the clock) too.
      this.offset = sample;
    } else {
      // Creep back by at most 0.5 ticks per second, so that jitter does not shake the render time.
      const dt = (arrivalMs - this.lastSampleMs) / 1000;
      this.offset = Math.max(sample, this.offset - 0.5 * Math.max(0, dt));
    }
    this.lastSampleMs = arrivalMs;
  }

  /** No view has said it yet: the server's tick `tick` falls on `atMs` (the end of the start's countdown). */
  anchor(tick: number, atMs: number): void {
    this.offset = tick - this.localTicks(atMs);
    this.lastSampleMs = atMs;
  }

  get latest(): PlayerView | undefined {
    return this.views[this.views.length - 1];
  }

  /** Estimated server tick right now (fractional); 0 before the clock runs. */
  now(ms: number): number {
    return this.offset === null ? 0 : Math.max(0, this.localTicks(ms) + this.offset);
  }

  renderTick(ms: number): number {
    return this.now(ms) - this.delay;
  }

  /** The two views around tick `t`. Null until the first view arrived. */
  at(t: number): Interpolated | null {
    const v = this.views;
    if (v.length === 0) return null;
    if (t <= v[0].tick) return { a: v[0], b: v.length > 1 ? v[1] : null, f: 0 };
    for (let i = v.length - 1; i >= 0; i--) {
      if (v[i].tick <= t) {
        const b = v[i + 1] ?? null;
        const f = b ? Math.min(1, (t - v[i].tick) / (b.tick - v[i].tick)) : 0;
        return { a: v[i], b, f };
      }
    }
    return { a: v[0], b: null, f: 0 };
  }
}

export interface EntityState {
  e: EntityView;
  x: number;
  y: number;
  /** Direction of travel (unit vector), or 0,0 when standing. */
  dx: number;
  dy: number;
}

/**
 * Entities at render time: those in the earlier view, moved towards their place in the later one. Entities that
 * are gone in the later view stay where they were (a death event hides them at its tick); projectiles that hit
 * close in on their target.
 */
export function interpolate(ip: Interpolated): EntityState[] {
  const { a, b, f } = ip;
  const later = new Map<number, EntityView>();
  if (b) for (const e of b.entities) later.set(e.id, e);
  const out: EntityState[] = [];
  for (const e of a.entities) {
    const n = later.get(e.id);
    if (n) {
      const dx = n.x - e.x;
      const dy = n.y - e.y;
      const len = Math.sqrt(dx * dx + dy * dy);
      let shown = f > 0.5 ? n : e;
      if (b && e.integrity !== n.integrity) {
        const integrity = contactIntegrity(e.integrity, n.integrity, e.id, b.events, a.tick + f * (b.tick - a.tick));
        if (shown.integrity !== integrity) shown = { ...shown, integrity };
      }
      out.push({ e: shown, x: e.x + dx * f, y: e.y + dy * f, dx: len > 1e-4 ? dx / len : 0, dy: len > 1e-4 ? dy / len : 0 });
    } else if (e.kind === "projectile" && e.targetId !== null) {
      const t = later.get(e.targetId) ?? a.entities.find((x) => x.id === e.targetId);
      if (t) out.push({ e, x: e.x + (t.x - e.x) * f, y: e.y + (t.y - e.y) * f, dx: 0, dy: 0 });
    } else {
      out.push({ e, x: e.x, y: e.y, dx: 0, dy: 0 });
    }
  }
  return out;
}
