// The hand's standing order next to a script that attacks. Pure.
//
// An Operative has one standing order. When the player walks somewhere and an assist script takes a last hit on
// the way, the script's attack replaces the walk in the rules core, and the Operative would stand at the Drone
// until the player clicks again: hand and script would fight over the figure. So the client remembers what the
// hand last ordered and gives that order again as soon as the script's shot has left (the attack event of the own
// Operative in a view), the target is gone, or 0.7 s have passed. The result is the stutter step of an orbwalker:
// walk, shoot, walk on, with the walk always the player's.
//
// At the level "No movement" a script must never move the Operative. An attack order that stays in force makes
// the core chase a target that walks away, so there the client ends the script's attack with a stop once its
// shot has left, if the hand has no order of its own to go back to.
//
// The order given again is the hand's own earlier command, sent by the client without a new input; it does not
// count as a new manual command (it gives the hand no fresh second of priority).
import type { Command, PlayerView } from "@cyberlane/protocol";

export type StandingOrder =
  | { type: "move"; x: number; y: number }
  | { type: "attackMove"; x: number; y: number; target?: number }
  | { type: "attack"; target: number; allowOwn?: boolean; keep?: boolean };

interface Pending {
  target: number;
  sinceTick: number;
}

/** Distance to the destination below which a walk counts as done. */
const ARRIVED = 0.6;

export class HandOrder {
  private order: StandingOrder | null = null;
  private pending: Pending | null = null;
  private readonly waitTicks: number;
  private readonly holdPosition: boolean;

  /** `holdPosition`: the package's level is "No movement" (the script's attack is ended with a stop when the hand has no order). */
  constructor(tickRate: number, holdPosition: boolean) {
    this.waitTicks = Math.round(0.7 * tickRate);
    this.holdPosition = holdPosition;
  }

  /** The hand's order in force, or null. */
  get standing(): StandingOrder | null {
    return this.order;
  }

  /** True while a script's attack waits for its shot. */
  get waiting(): boolean {
    return this.pending !== null;
  }

  /** The hand gave a command. Casts and purchases leave the standing order as it is. */
  hand(command: Command): void {
    if (command.type === "move") this.order = { type: "move", x: command.x, y: command.y };
    else if (command.type === "attackMove") this.order = command.target !== undefined ? { type: "attackMove", x: command.x, y: command.y, target: command.target } : { type: "attackMove", x: command.x, y: command.y };
    else if (command.type === "attack") this.order = { ...command };
    else if (command.type === "stop") this.order = null;
    else return;
    // The hand has the Operative again: nothing of the script's is waited for.
    this.pending = null;
  }

  /**
   * The hand cast a gap closer (a dash, leap or blink): the core ends every order given before it, and nothing
   * the hand ordered earlier may be given again after a script's next shot.
   */
  escaped(): void {
    this.order = null;
  }

  /**
   * The player pressed a key of the script: what the script does next is what the player asked for, so the hand's
   * earlier order is not given again after the script's next shot.
   */
  handOver(): void {
    this.order = null;
    this.pending = null;
  }

  /** A command of the script went out. */
  script(command: Command, tick: number): void {
    if (command.type === "attack") {
      // An order repeated for the same target (scripts send it until the shot leaves) keeps its first tick.
      if (this.pending?.target !== command.target) this.pending = { target: command.target, sinceTick: tick };
    } else if (command.type === "move" || command.type === "stop" || command.type === "attackMove") {
      // The script steers (level "Fully scripted"): the hand's order is over, and nothing is given again.
      this.order = null;
      this.pending = null;
    }
  }

  /**
   * Called with every view. Returns the command to send now, or null: the hand's order given again after the
   * script's shot, or a stop that ends the script's attack at "No movement".
   */
  onView(view: PlayerView): Command | null {
    const self = view.self;
    if (!self.alive) {
      this.order = null;
      this.pending = null;
      return null;
    }
    const seen = (id: number): boolean => view.entities.some((e) => e.id === id) || view.structures.some((s) => s.id === id && s.status === "up");
    // The hand's order ends by itself: arrived, or its target is gone.
    const o = this.order;
    if (o) {
      if (o.type === "attack" && !seen(o.target)) this.order = null;
      else if (o.type !== "attack" && this.pending === null && Math.hypot(o.x - self.x, o.y - self.y) < ARRIVED) this.order = null;
    }
    const p = this.pending;
    if (!p) return null;
    const fired = view.events.some((e) => e.type === "attack" && e.attacker === self.id && e.target === p.target);
    if (!fired && !this.aboutToFire(view, p) && seen(p.target) && view.tick - p.sinceTick < this.waitTicks) return null;
    this.pending = null;
    const back = this.order;
    if (back) {
      if (back.type === "move" && Math.hypot(back.x - self.x, back.y - self.y) < ARRIVED) {
        this.order = null;
        return this.holdPosition ? { type: "stop" } : null;
      }
      return { ...back };
    }
    return this.holdPosition ? { type: "stop" } : null;
  }

  /**
   * The view shows the script's attack order in force, the attack ready and the target in reach: the core fires
   * within the window that is open now, so an order sent now (it takes effect when this window ends) comes after
   * the shot. That saves the window it takes to see the attack event, which is what a script that walks by
   * itself does too ("send the move in the very next window", docs/scripting/tutorial.md).
   */
  private aboutToFire(view: PlayerView, p: Pending): boolean {
    const self = view.self;
    if (view.tick <= p.sinceTick || self.order !== "attack" || self.targetId !== p.target || self.attackReadyIn > 1) return false;
    const t = view.entities.find((e) => e.id === p.target) ?? view.structures.find((s) => s.id === p.target);
    return t !== undefined && Math.hypot(t.x - self.x, t.y - self.y) - t.radius <= self.attackRange;
  }
}
