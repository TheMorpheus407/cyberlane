import type { PlayerView } from "@cyberlane/protocol";
import { ATTACK_WINDUP_TICKS } from "@cyberlane/sim";

interface Point { x: number; y: number }
/**
 * A target as it is drawn (`x`, `y`: the interpolated place, a moment in the past). `serverX`, `serverY` and `drift`
 * say where the core has it: its place in the newest view and how far it can have walked since then.
 */
interface Target extends Point { radius: number; height?: number; serverX?: number; serverY?: number; drift?: number }
/** `x`, `y`: where the own Operative is drawn; `coreX`, `coreY`: where the prediction has it without the display's smoothing. */
export interface AttackPrediction extends Point { mode: string; target: number | null; range: number; coreX?: number; coreY?: number }

/**
 * What is shown as launched arrives: the client starts an attack only when the core is sure to
 * start it too. The core tests the range with both bodies where they are now. The client knows the target's place
 * only from the newest view, so it counts the target as far away as it can have walked since (`drift`), from the
 * own Operative's predicted place. An attack the client does not foresee is shown when the core's own arrives.
 */
function surelyInRange(p: AttackPrediction, target: Target): boolean {
  const dx = (target.serverX ?? target.x) - (p.coreX ?? p.x);
  const dy = (target.serverY ?? target.y) - (p.coreY ?? p.y);
  return Math.hypot(dx, dy) + (target.drift ?? 0) <= p.range + target.radius;
}

type ShotView = {
  tick: number;
  self: Pick<PlayerView["self"], "id" | "attackCooldown" | "attackReadyIn" | "alive">;
  entities: ReadonlyArray<Pick<PlayerView["entities"][number], "id" | "sourceId" | "targetId" | "kind" | "subtype">>;
};

export interface Flight extends Point {
  target: number;
  order: number;
  firedTick: number;
  launchTick: number | null;
  hitTick: number | null;
  estimateHit: number;
  lastMs: number;
  withdrawn: number | null;
  dx: number;
  dy: number;
  travel: number;
  h: number;
  opacity: number;
  burning: boolean;
  amplified?: boolean;
  projectile: number | null;
  awaitingMuzzle?: boolean;
  /** Suppresses drawing the ranged projectile mesh (used for VOLTY melee bonks while still covering the server shot). */
  hideBolt?: boolean;
  /** Fits remaining flight motion linearly onto `hitTick` so the tip arrives on the impact frame instead of stalling early. */
  syncedArrival?: boolean;
}

const CONFIRM_SLACK = 9;
const FADE_MS = 120;

// The muzzle responds in the input frame. Until the launch arrives, budget time for the command
// window and interpolation. Confirmation changes the remaining flight time, never the head position.
export class AttackFlights {
  readonly shots: Flight[] = [];
  readonly stats = { fired: 0, confirmed: 0, takenBack: 0 };
  holdUntil = -Infinity;
  lastFiredMs = 0;
  burning = false;
  /**
   * The target of the attack that has started in the prediction, as in the core (sim systems/swing.ts): it began
   * at most ATTACK_WINDUP_TICKS before the attack was ready with the target in range, and is released when ready
   * wherever the target has gone; the predicted Operative stands for it.
   */
  swing: number | null = null;
  private readyTick = 0;
  private cooldown = 30;
  private order = -1;
  private readonly speed: number;
  private readonly windowTicks: number;
  private readonly tickRate: number;
  // The interpolator can still show the last snapshot containing a projectile after its damage event.
  private readonly coveredUntil = new Map<number, number>();

  constructor(speed: number, windowTicks: number, tickRate: number) {
    this.speed = speed;
    this.windowTicks = windowTicks;
    this.tickRate = tickRate;
  }

  get currentOrder(): number { return this.order; }
  setOrder(n: number): void { this.order = n; }

  renumber(from: number, to: number): void {
    if (this.order === from) this.order = to;
    for (const s of this.shots) if (s.order === from) s.order = to;
  }

  onView(view: ShotView): void {
    this.cooldown = Math.max(1, view.self.attackCooldown);
    this.readyTick = Math.max(this.readyTick, view.tick + view.self.attackReadyIn);
    if (!view.self.alive) this.takeBackAll(performance.now());
    const present = new Set<number>();
    for (const e of view.entities) {
      if (e.kind !== "projectile" || e.subtype !== "basic" || e.sourceId !== view.self.id) continue;
      present.add(e.id);
      if (this.coveredUntil.has(e.id)) continue;
      const shot = this.shots.find(s => s.target === e.targetId && s.launchTick !== null && s.withdrawn === null && s.projectile === null && (s.hitTick === null || s.hitTick >= view.tick - 2));
      if (shot) {
        shot.projectile = e.id;
        this.coveredUntil.set(e.id, Infinity);
      }
    }
    for (const [id, end] of this.coveredUntil) {
      if (end === Infinity && !present.has(id)) this.coveredUntil.set(id, view.tick);
    }
  }

  covers(target: number | null, projectileId?: number): boolean {
    if (projectileId !== undefined) return this.coveredUntil.has(projectileId);
    return this.shots.some(s => s.target === target && s.withdrawn === null);
  }

  confirm(target: number | null, tick?: number): boolean {
    const shot = this.shots.find(s => s.launchTick === null && s.withdrawn === null && (target === null || s.target === target));
    if (!shot) return false;
    shot.launchTick = tick ?? shot.firedTick + this.windowTicks;
    shot.estimateHit += shot.launchTick - shot.firedTick - this.windowTicks;
    this.stats.confirmed++;
    return true;
  }

  scheduleHit(target: number, tick: number): void {
    const shot = this.shots.find(s => s.target === target && s.launchTick !== null && s.hitTick === null && s.withdrawn === null);
    if (shot) shot.hitTick = tick;
  }

  refused(order: number, now: number): void {
    for (const s of this.shots) if (s.order === order && s.launchTick === null) this.withdraw(s, now);
  }

  takeBackAll(now: number): void {
    for (const s of this.shots) if (s.launchTick === null) this.withdraw(s, now);
  }

  /** True while the core's own shot of this flight is in the newest view: the flight lasts as long as that shot does. */
  private inFlight(s: Flight): boolean {
    return s.projectile !== null && this.coveredUntil.get(s.projectile) === Infinity;
  }

  private withdraw(s: Flight, now: number): void {
    if (s.withdrawn !== null) return;
    s.withdrawn = now;
    this.stats.takenBack++;
  }

  /** Seconds until the next foreseen basic shot when locked onto a target in range, or null if not imminent. */
  nextReadySeconds(est: number, p: AttackPrediction, at: (id: number) => Target | null, alive: boolean): number | null {
    if (!alive || p.mode !== "attack" || p.target === null) return null;
    const target = at(p.target);
    if (!target) return null;
    if (this.swing !== p.target && Math.hypot(target.x - p.x, target.y - p.y) > p.range + target.radius) return null;
    const waitTicks = Math.max(this.readyTick, this.holdUntil) - est;
    if (waitTicks <= 0) return null;
    return waitTicks / this.tickRate;
  }

  update(now: number, est: number, p: AttackPrediction, at: (id: number) => Target | null, alive: boolean, render = est - this.windowTicks * 1.5): boolean {
    for (const [id, end] of this.coveredUntil) if (render >= end) this.coveredUntil.delete(id);
    let fired = false;
    const target = p.target === null ? null : at(p.target);
    // A new order, another target, the target's loss or the own wind-up end a started attack unreleased.
    if (!alive || p.mode !== "attack" || !target || this.swing !== p.target || est < this.holdUntil) this.swing = null;
    if (alive && p.mode === "attack" && p.target !== null && target && est >= this.holdUntil) {
      const dx = target.x - p.x;
      const dy = target.y - p.y;
      const distance = Math.hypot(dx, dy);
      if (this.swing === null && est >= this.readyTick - ATTACK_WINDUP_TICKS && surelyInRange(p, target)) this.swing = p.target;
      if (this.swing !== null && est >= this.readyTick) {
        this.swing = null;
        const ux = dx / (distance || 1);
        const uy = dy / (distance || 1);
        const offset = Math.min(distance, 0.65);
        this.shots.push({
          target: p.target, order: this.order, firedTick: est, launchTick: null, hitTick: null, withdrawn: null,
          estimateHit: est + this.windowTicks + Math.max(1, Math.ceil((distance - target.radius) / this.speed * this.tickRate) - 1),
          x: p.x + ux * offset, y: p.y + uy * offset, h: 1.25, dx: ux, dy: uy,
          lastMs: now, travel: 0, opacity: 1, burning: this.burning, projectile: null,
        });
        this.readyTick = est + this.cooldown;
        this.stats.fired++;
        this.lastFiredMs = now;
        fired = true;
      }
    }
    for (let i = this.shots.length - 1; i >= 0; i--) {
      const s = this.shots[i];
      if (s.hitTick !== null && render >= s.hitTick) {
        this.shots.splice(i, 1);
        continue;
      }
      const t = at(s.target);
      const expired = s.launchTick === null ? est > s.firedTick + 2 * this.windowTicks + CONFIRM_SLACK : render > s.estimateHit + this.tickRate * 2 && s.hitTick === null && !this.inFlight(s);
      if (!t || expired) this.withdraw(s, now);
      if (s.withdrawn !== null) {
        s.opacity = Math.max(0, 1 - (now - s.withdrawn) / FADE_MS);
        if (!s.opacity) this.shots.splice(i, 1);
      } else if (s.awaitingMuzzle) {
        s.lastMs = now;
      } else if (t) {
        const elapsed = Math.max(0, now - s.lastMs) * this.tickRate / 1000;
        const remaining = (s.hitTick ?? s.estimateHit) - render;
        const dx = t.x - s.x;
        const dy = t.y - s.y;
        const distance = Math.hypot(dx, dy);
        if (distance > 0.001) {
          s.dx = dx / distance;
          s.dy = dy / distance;
        }
        const remEff = s.syncedArrival
          ? (s.hitTick === null ? Math.max(0.5, remaining) : Math.max(0.01, remaining))
          : (s.hitTick === null ? Math.max(1.5, remaining) : Math.max(0.01, remaining - 0.35));
        const fraction = elapsed / (remEff + elapsed);
        const step = Math.max(0, distance - t.radius * 0.78) * fraction;
        s.x += s.dx * step;
        s.y += s.dy * step;
        s.travel += step;
        s.h += ((t.height ?? 0.6) - s.h) * fraction;
        s.lastMs = now;
      }
    }
    return fired;
  }
}
