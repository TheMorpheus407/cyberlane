// The queued cast: a targeted Program cast on a unit beyond its range makes the Operative walk towards the unit
// and casts as soon as it is in range. The core has no such order (it refuses the cast as out of range), so this
// is the client's own, and scripts have to do the same themselves.
//
// It ends when the player gives an order of their own (move, stop, attack, attack-move, another cast, Esc), when
// the unit leaves sight or dies (with a message), when the Operative goes offline, and when the Program can no
// longer be cast for a reason walking does not cure (no charge, not enough Bandwidth). A cast the core still finds
// out of range (the unit walked on in the meantime) is queued again, at most twice.
//
// Pure: the game hands in what it sees each frame and carries out the step this returns.
import type { ProgramInfo } from "../programs/model.ts";
import { CAST_REASON_TEXT } from "./castAim.ts";

export interface QueuedCast {
  slot: number;
  info: ProgramInfo;
  /** Handle of the unit. */
  target: number;
  /** The player's order count when it was queued: any later order of the player's own ends it. */
  stamp: number;
  /** Where the last move order went, and the tick before which no new route is planned. */
  goalX: number;
  goalY: number;
  nextPlan: number;
  /** Casts the core refused as out of range that were queued again. */
  retries: number;
}

export interface QueueView {
  /** Estimated server tick of the present. */
  est: number;
  alive: boolean;
  /** The own Operative (the prediction). */
  sx: number;
  sy: number;
  /** The unit as drawn, with its direction of travel (unit vector or 0) and speed; null if it is not in sight. */
  target: { x: number; y: number; radius: number; dx: number; dy: number; moveSpeed: number } | null;
  /** The views reported the unit's death. */
  died: boolean;
  /** Cast range of the stage that would be cast (centre to edge). */
  castRange: number;
  /** Ticks between the drawn picture of the unit and the cast reaching the core (render delay plus one window). */
  aheadTicks: number;
  tickRate: number;
  /** Why the cast could not go out at that point now, as the quick-cast check says (null: it could). */
  check(tx: number, ty: number): string | null;
}

export type QueueStep =
  | { kind: "idle" }
  | { kind: "wait" }
  | { kind: "move"; x: number; y: number }
  /** Cast now at the unit (the point is where the unit is expected when the cast applies). */
  | { kind: "cast"; x: number; y: number; queued: QueuedCast }
  | { kind: "cancel"; reason: string | null };

/** A queued cast goes out this far inside the cast range (the server checks with its own positions). */
export const QUEUE_MARGIN = 0.25;
/** Ticks between two new routes towards a moving unit (as the core's chase, systems/orders.ts). */
const REPLAN_TICKS = 6;
const REPLAN_DISTANCE = 0.75;
/** Reasons that walking does not cure: the queued cast ends with them. */
const WAITABLE = new Set(["outOfRange", "busy", "disabled", "rooted"]);

export class CastQueue {
  current: QueuedCast | null = null;

  queue(slot: number, info: ProgramInfo, target: number, stamp: number): QueuedCast {
    this.current = { slot, info, target, stamp, goalX: Number.NaN, goalY: Number.NaN, nextPlan: -Infinity, retries: 0 };
    return this.current;
  }

  /** The player gave an order of their own. */
  cancel(): void {
    this.current = null;
  }

  /**
   * A cast that came from the queue was refused as out of range: queued again (at most twice) if the player has
   * given no order since. Returns true if it was.
   */
  requeue(q: QueuedCast, stamp: number): boolean {
    if (q.retries >= 2 || q.stamp !== stamp || this.current !== null) return false;
    this.current = { ...q, retries: q.retries + 1, nextPlan: -Infinity, goalX: Number.NaN, goalY: Number.NaN };
    return true;
  }

  /** One frame: what to do now. */
  step(v: QueueView): QueueStep {
    const q = this.current;
    if (!q) return { kind: "idle" };
    if (!v.alive) {
      this.current = null;
      return { kind: "cancel", reason: null };
    }
    if (!v.target) {
      this.current = null;
      return { kind: "cancel", reason: `${q.info.name}: ${v.died ? "target gone" : "target out of sight"}` };
    }
    // Where the unit will be when the cast reaches the core: a unit that walks is taken that far along its way.
    const ahead = (v.aheadTicks * v.target.moveSpeed) / v.tickRate;
    const tx = v.target.x + v.target.dx * ahead;
    const ty = v.target.y + v.target.dy * ahead;
    const reason = v.check(tx, ty);
    const dist = Math.hypot(tx - v.sx, ty - v.sy);
    if (reason === null && dist <= v.castRange + v.target.radius - QUEUE_MARGIN) {
      this.current = null;
      return { kind: "cast", x: tx, y: ty, queued: q };
    }
    if (reason !== null && !WAITABLE.has(reason)) {
      this.current = null;
      return { kind: "cancel", reason: `${q.info.name}: ${CAST_REASON_TEXT[reason] ?? reason}` };
    }
    if (v.est >= q.nextPlan && !(Math.hypot(tx - q.goalX, ty - q.goalY) < REPLAN_DISTANCE)) {
      q.nextPlan = v.est + REPLAN_TICKS;
      q.goalX = tx;
      q.goalY = ty;
      return { kind: "move", x: tx, y: ty };
    }
    return { kind: "wait" };
  }
}
