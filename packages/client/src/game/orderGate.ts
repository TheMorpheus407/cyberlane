// Which views may steer the predicted Operative. The prediction runs an own order in the frame it is given; the
// views keep showing the Operative under its earlier order until that command took effect on the server, a
// window later and under lag much later. Anything that follows the server's order (a target the Operative took by
// itself on guard or in an attack-move) must wait for a view from after that moment, or the figure turns back to a target the player has just
// left. Pure.

export type FollowStep = { kind: "attack"; target: number } | { kind: "move"; x: number; y: number } | { kind: "stand" } | null;

interface OwnOrderView {
  alive: boolean;
  order: "none" | "move" | "attack";
  targetId: number | null;
  attackMove: { x: number; y: number } | null;
}

/**
 * What the prediction takes over from the server's Operative where the core chooses for it: the target it took by
 * itself (standing guard, sim systems/orders.ts, or an attack-move), the walk on to an attack-move's point after
 * that target fell, and the standing still when the core let a target go that the prediction still attacks. Null
 * when there is nothing to take over, and always null for a view that does not show the latest own order yet.
 */
export function followAttackMove(self: OwnOrderView, tick: number, est: number, gate: OrderGate, predicted: { mode: string; target: number | null }): FollowStep {
  if (!self.alive || !gate.current(tick, est)) return null;
  if (self.order === "attack" && self.targetId !== null && (predicted.mode !== "attack" || predicted.target !== self.targetId)) return { kind: "attack", target: self.targetId };
  if (self.attackMove !== null && self.order === "move" && predicted.mode !== "move") return { kind: "move", x: self.attackMove.x, y: self.attackMove.y };
  if (self.order === "none" && predicted.mode === "attack") return { kind: "stand" };
  return null;
}

/** An acknowledgement that has not come after this many ticks no longer holds the views back. */
const ACK_TIMEOUT_TICKS = 45;

export class OrderGate {
  private n = -1;
  private sentAt = 0;
  private applies: number | null = null;

  /** An own command that changes or ends the standing order went out (or is held to go out) at tick `est`. */
  ordered(n: number, est: number): void {
    this.n = n;
    this.sentAt = est;
    this.applies = null;
  }

  /** The server put command `n` into the window that takes effect at tick `applies`. */
  ack(n: number, applies: number): void {
    if (n === this.n) this.applies = applies;
  }

  /** Command `n` never takes effect: the views count again as they are. */
  forget(n: number): void {
    if (n === this.n) this.n = -1;
  }

  /** True if a view of tick `tick` shows the Operative under the latest own order. */
  current(tick: number, est: number): boolean {
    if (this.n < 0) return true;
    if (this.applies === null) return est - this.sentAt > ACK_TIMEOUT_TICKS;
    return tick > this.applies;
  }
}
