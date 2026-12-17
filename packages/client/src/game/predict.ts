// Prediction of the own Operative. A command moves the predicted body at once; the server applies the same
// command at the next window boundary. So the server's body follows the predicted one with a lead of
// (tick the command takes effect - tick it was issued), which the acknowledgement tells exactly. Each view is
// compared with the predicted position one lead earlier; a real difference (a push, a refused command, a
// different route) is applied to the prediction at once and faded out on screen within about 100 ms.
import type { PlayerView } from "@cyberlane/protocol";
import type { Nav } from "./nav.ts";

interface PendingCommand {
  n: number;
  kind: "move" | "attack" | "stop";
  /** Estimated server tick when it was issued (fractional). */
  issued: number;
  /** Tick at which the server applies it, once acknowledged. */
  applies: number | null;
  /** Sequence number in the core, for matching `rejected` events. */
  seq: number | null;
}

interface Sample {
  t: number;
  x: number;
  y: number;
}

export interface TargetInfo {
  x: number;
  y: number;
  radius: number;
}

/** Copied from the core (systems/orders.ts) so the predicted chase plans when the server's does. */
const CHASE_REPLAN = 6;
const CHASE_TOLERANCE = 0.75;
/** Differences below this are rounding and are left alone. */
const DEAD_ZONE = 0.04;
/** Above this a correction is shown as a jump (respawn, a long refused move). */
const SNAP_DISTANCE = 4;
const SMOOTH_HALF_LIFE_MS = 60;
const HISTORY_TICKS = 150;

export class Predictor {
  x = 0;
  y = 0;
  mode: "idle" | "move" | "attack" = "idle";
  target: number | null = null;
  alive = false;
  /** Metres per tick, from the latest view. */
  speed = 5 / 30;
  range = 6;
  radius = 0.5;
  facingX = 1;
  facingY = 0;
  moving = false;
  /** Estimated tick until which the Operative stands for its own wind-up or channel (the core holds it, movement.ts). */
  holdUntil = -Infinity;
  /** Target of the own attack that has started (AttackFlights.swing): the Operative stands for it instead of following. */
  swing: number | null = null;
  readonly stats = { corrections: 0, largest: 0, total: 0 };

  private path: number[] = [];
  private idx = 0;
  private chaseAt = 0;
  private chaseX = -1e9;
  private chaseY = -1e9;
  private offX = 0;
  private offY = 0;
  private lastTick: number | null = null;
  private history: Sample[] = [];
  private commands: PendingCommand[] = [];
  private readonly nav: Nav;

  constructor(nav: Nav) {
    this.nav = nav;
  }

  get visualX(): number {
    return this.x + this.offX;
  }

  get visualY(): number {
    return this.y + this.offY;
  }

  /** The remaining route, for drawing the path line. */
  get route(): number[] {
    return this.path.slice(this.idx);
  }

  private record(n: number, kind: PendingCommand["kind"], now: number): void {
    this.commands.push({ n, kind, issued: now, applies: null, seq: null });
  }

  /** Returns false if the server will refuse the move (no route), in which case nothing moves. */
  issueMove(n: number, gx: number, gy: number, now: number): boolean {
    if (!this.alive) return false;
    this.record(n, "move", now);
    const bent = this.idx < this.path.length ? this.nav.retarget(this.path, this.idx, this.x, this.y, gx, gy, this.radius) : null;
    if (bent) {
      this.path = bent;
    } else {
      const p = this.nav.path(this.x, this.y, gx, gy, this.radius);
      if (!p) {
        this.halt();
        return false;
      }
      this.path = p;
      this.idx = 0;
    }
    this.mode = "move";
    this.target = null;
    return true;
  }

  issueAttack(n: number, target: number, now: number): void {
    if (!this.alive) return;
    this.record(n, "attack", now);
    this.mode = "attack";
    this.target = target;
    this.chaseAt = 0;
    this.chaseX = -1e9;
    this.chaseY = -1e9;
  }

  /** Turns the drawn Operative towards a point (a cast aims there). */
  face(x: number, y: number): void {
    const dx = x - this.x;
    const dy = y - this.y;
    const d = Math.sqrt(dx * dx + dy * dy);
    if (d > 1e-3) {
      this.facingX = dx / d;
      this.facingY = dy / d;
    }
  }

  /** Follows an attack the server's Operative took by itself (attack-move): no command of its own. */
  adoptAttack(target: number): void {
    if (!this.alive) return;
    this.mode = "attack";
    this.target = target;
    this.chaseAt = 0;
    this.chaseX = -1e9;
    this.chaseY = -1e9;
  }

  /** Walks on to a point the server's Operative walks to by itself (an attack-move after its target fell). */
  adoptMove(gx: number, gy: number): void {
    if (!this.alive) return;
    const p = this.nav.path(this.x, this.y, gx, gy, this.radius);
    if (!p) return;
    this.path = p;
    this.idx = 0;
    this.mode = "move";
    this.target = null;
  }

  /**
   * An own gap closer (dash, leap, blink): the core ends every order given before the cast with it (sim
   * programs/move.ts), so the prediction stops chasing and walking in the same frame; the figure stands where the
   * gap closer ends until the player orders something.
   */
  endOrder(): void {
    this.halt();
  }

  issueStop(n: number, now: number): void {
    if (!this.alive) return;
    this.record(n, "stop", now);
    this.halt();
  }

  /**
   * The server put the Operative somewhere else (Uplink, a blink): the route planned from the old place leads
   * back there, and walking it would pull the drawn figure away from the server's until the next view.
   * An order the server ended with the jump ends here too; one that goes on is planned again from here.
   */
  private replanAfterJump(orderEnded: boolean): void {
    if (orderEnded || this.mode === "idle") {
      this.halt();
    } else if (this.mode === "attack") {
      this.path = [];
      this.idx = 0;
      this.chaseAt = 0;
      this.chaseX = -1e9;
      this.chaseY = -1e9;
    } else {
      const n = this.path.length;
      const route = n >= 2 ? this.nav.path(this.x, this.y, this.path[n - 2], this.path[n - 1], this.radius) : null;
      if (!route) {
        this.halt();
        return;
      }
      this.path = route;
      this.idx = 0;
    }
  }

  private halt(): void {
    this.mode = "idle";
    this.target = null;
    this.path = [];
    this.idx = 0;
  }

  ack(n: number, applies: number, seq: number): void {
    const c = this.commands.find((x) => x.n === n);
    if (c) {
      c.applies = applies;
      c.seq = seq;
    }
  }

  /** Command `from` is sent again (or for the first time) as `to`: it waits for its acknowledgement again. */
  renumber(from: number, to: number): void {
    for (const c of this.commands) {
      if (c.n !== from) continue;
      c.n = to;
      c.applies = null;
      c.seq = null;
    }
  }

  /** The server refused command `n` before the core saw it: it never takes effect. */
  refused(n: number): void {
    this.commands = this.commands.filter((x) => x.n !== n);
  }

  /** The core refused the command with sequence number `seq` when applying it. */
  rejected(seq: number): void {
    const c = this.commands.find((x) => x.seq === seq);
    if (!c) return;
    // A refused move stops the server's Operative; a refused attack leaves it doing what it did. Either way the
    // prediction stops chasing and lets the next views pull it to where the server is.
    if (c.kind === "move" || (c.kind === "attack" && this.mode === "attack")) this.halt();
  }

  /** Advances the prediction to estimated server tick `now`. */
  update(now: number, frameMs: number, lookup: (handle: number) => TargetInfo | null): void {
    const decay = Math.pow(0.5, frameMs / SMOOTH_HALF_LIFE_MS);
    this.offX *= decay;
    this.offY *= decay;
    if (Math.abs(this.offX) < 1e-3) this.offX = 0;
    if (Math.abs(this.offY) < 1e-3) this.offY = 0;
    const dt = this.lastTick === null ? 0 : Math.max(0, Math.min(10, now - this.lastTick));
    this.lastTick = now;
    if (!this.alive) return;
    if (this.mode === "attack" && this.target !== null) {
      const t = lookup(this.target);
      if (!t) {
        this.halt();
      } else {
        const reach = this.range + Math.max(0, this.radius - 0.5) + t.radius;
        const dx = t.x - this.x;
        const dy = t.y - this.y;
        if (dx * dx + dy * dy <= reach * reach || this.swing === this.target) {
          this.path = [];
          this.idx = 0;
          const d = Math.sqrt(dx * dx + dy * dy);
          if (d > 1e-3) {
            this.facingX = dx / d;
            this.facingY = dy / d;
          }
        } else if (this.idx >= this.path.length || (now >= this.chaseAt && this.movedSince(t))) {
          this.chaseAt = now + CHASE_REPLAN;
          this.chaseX = t.x;
          this.chaseY = t.y;
          const bent = this.idx < this.path.length ? this.nav.retarget(this.path, this.idx, this.x, this.y, t.x, t.y, this.radius) : null;
          const p = bent ?? this.nav.path(this.x, this.y, t.x, t.y, this.radius);
          if (!p) this.halt();
          else {
            this.path = p;
            if (!bent) this.idx = 0;
          }
        }
      }
    }
    const x0 = this.x;
    const y0 = this.y;
    // During the own wind-up or channel the order stays, but the Operative does not walk.
    if (now >= this.holdUntil) this.follow(this.speed * Math.min(dt, now - Math.max(this.holdUntil, now - dt)));
    const mx = this.x - x0;
    const my = this.y - y0;
    const m = Math.sqrt(mx * mx + my * my);
    this.moving = m > 1e-5;
    if (this.moving) {
      this.facingX = mx / m;
      this.facingY = my / m;
    }
    if (this.mode === "move" && this.idx >= this.path.length) this.mode = "idle";
    this.history.push({ t: now, x: this.x, y: this.y });
    while (this.history.length > 2 && this.history[0].t < now - HISTORY_TICKS) this.history.shift();
  }

  private movedSince(t: TargetInfo): boolean {
    const dx = t.x - this.chaseX;
    const dy = t.y - this.chaseY;
    return dx * dx + dy * dy > CHASE_TOLERANCE * CHASE_TOLERANCE;
  }

  private follow(budgetIn: number): void {
    let budget = budgetIn;
    while (budget > 0 && this.idx < this.path.length) {
      const dx = this.path[this.idx] - this.x;
      const dy = this.path[this.idx + 1] - this.y;
      const d = Math.sqrt(dx * dx + dy * dy);
      if (d <= budget) {
        this.x = this.path[this.idx];
        this.y = this.path[this.idx + 1];
        this.idx += 2;
        budget -= d;
      } else {
        this.x += (dx / d) * budget;
        this.y += (dy / d) * budget;
        budget = 0;
      }
    }
  }

  private historyAt(t: number): Sample | null {
    const h = this.history;
    if (h.length === 0 || t < h[0].t) return null;
    if (t >= h[h.length - 1].t) return h[h.length - 1];
    let lo = 0;
    let hi = h.length - 1;
    while (hi - lo > 1) {
      const mid = (lo + hi) >> 1;
      if (h[mid].t <= t) lo = mid;
      else hi = mid;
    }
    const a = h[lo];
    const b = h[hi];
    const f = b.t > a.t ? (t - a.t) / (b.t - a.t) : 0;
    return { t, x: a.x + (b.x - a.x) * f, y: a.y + (b.y - a.y) * f };
  }

  /** Reconciles with the server's view of the own Operative. */
  onView(view: PlayerView): void {
    const s = view.self;
    this.speed = s.moveSpeed / 30;
    this.range = s.attackRange;
    this.radius = s.radius;
    if (!s.alive) {
      this.alive = false;
      this.halt();
      this.history = [];
      this.commands = [];
      this.x = s.x;
      this.y = s.y;
      this.offX = 0;
      this.offY = 0;
      return;
    }
    if (!this.alive) {
      // First view or a respawn: start where the server says.
      this.alive = true;
      this.halt();
      this.history = [];
      this.x = s.x;
      this.y = s.y;
      this.offX = 0;
      this.offY = 0;
      return;
    }
    const T = view.tick;
    // The command in force at T is the last one the server applied at or before T.
    let k = -1;
    for (let i = 0; i < this.commands.length; i++) {
      const a = this.commands[i].applies;
      if (a !== null && a <= T) k = i;
    }
    if (k > 0) this.commands.splice(0, k);
    const inForce = k >= 0 ? this.commands[0] : null;
    if (inForce && inForce.applies !== null && inForce.applies < T && s.order === "none" && !s.moving && this.mode !== "idle") {
      // The server ended the order before the prediction noticed: an attack whose target died or went out of
      // sight, a walk that an Uplink's arrival cut short.
      const later = this.commands.slice(1).some((c) => c.applies === null || c.applies > T);
      if (!later) this.halt();
    }
    const lead = inForce && inForce.applies !== null ? inForce.applies - inForce.issued : 0;
    const tau = T - lead;
    const next = this.commands[inForce ? 1 : 0];
    if (next && next.issued <= tau) return; // at tau the prediction already ran a command the server had not
    const p = this.historyAt(tau);
    if (!p) return;
    const ex = s.x - p.x;
    const ey = s.y - p.y;
    const d = Math.sqrt(ex * ex + ey * ey);
    if (d < DEAD_ZONE) return;
    if (d <= SNAP_DISTANCE) {
      this.x += ex;
      this.y += ey;
      // Include history[last] when tau lies at or past the newest sample (e.g. multiple views in one slow frame)
      // so the next view does not compare against an unshifted sample and apply the same correction twice.
      const clamped = Math.min(tau, this.history[this.history.length - 1].t);
      for (const h of this.history) {
        if (h.t >= clamped) {
          h.x += ex;
          h.y += ey;
        }
      }
      this.offX -= ex;
      this.offY -= ey;
    } else {
      // A large server jump (Uplink arrival, blink): snap directly to the server's position and reset pre-jump
      // history so subsequent views cannot interpolate across the discontinuity or double-apply the jump vector.
      this.x = s.x;
      this.y = s.y;
      this.offX = 0;
      this.offY = 0;
      this.history = [{ t: tau, x: s.x, y: s.y }];
      const later = this.commands.length > (inForce ? 1 : 0);
      this.replanAfterJump(s.order === "none" && !s.moving && !later);
    }
    this.stats.corrections++;
    this.stats.total += d;
    if (d > this.stats.largest) this.stats.largest = d;
  }
}
