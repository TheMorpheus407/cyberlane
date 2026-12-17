import type { PlayerView, SelfView } from "@cyberlane/protocol";
import type { Point } from "../pointer.ts";

type MoveView = Pick<PlayerView, "tick" | "events"> & {
  self: Pick<SelfView, "alive" | "attackMove" | "order" | "route" | "x" | "y">;
};

function sameGoal(goal: Point, x: number, y: number): boolean {
  // The server rounds coordinates to hundredths before sending them.
  return Math.abs(goal.x - x) <= 0.01 && Math.abs(goal.y - y) <= 0.01;
}

export class MoveGuideModel {
  private pending: { n: number; goal: Point } | null = null;
  private acknowledged: { goal: Point; applies: number; seq: number } | null = null;

  walked(previous: (Point & { alive: boolean }) | undefined, self: MoveView["self"]): boolean {
    if (!previous?.alive || !self.alive) return false;
    const distance = Math.hypot(self.x - previous.x, self.y - previous.y);
    return distance > 0.035 && distance < 2.8 && (self.route.length > 0 || self.order === "move" || self.attackMove !== null);
  }

  ordered(n: number, route: readonly number[]): void {
    if (route.length < 2) return;
    // Use the path endpoint because a click near a wall can snap to a different point.
    this.pending = { n, goal: { x: route[route.length - 2], y: route[route.length - 1] } };
  }

  ack(n: number, applies: number, seq: number): void {
    if (this.pending?.n !== n) return;
    this.acknowledged = { goal: this.pending.goal, applies, seq };
    this.pending = null;
  }

  observe(previous: Point | undefined, { self, tick, events }: MoveView): boolean {
    const move = this.acknowledged;
    if (!move || tick <= move.applies) return false;

    const { route } = self;
    // A short walk can finish before the next view and leave an empty route.
    const followsClick = self.alive && self.attackMove === null && (route.length > 0
      ? self.order === "move" && sameGoal(move.goal, route[route.length - 2], route[route.length - 1])
      : self.order !== "attack" && sameGoal(move.goal, self.x, self.y));
    if (!followsClick || events.some(e => e.type === "rejected" && e.seq === move.seq)) {
      this.acknowledged = null;
      return false;
    }
    if (route.length === 0) this.acknowledged = null;
    return previous !== undefined && (self.x !== previous.x || self.y !== previous.y);
  }
}

export function moveGuideAnchor(self: { alive: boolean; radius: number }, position: Point, fieldOpen: boolean): Point | null {
  if (!fieldOpen || !self.alive) return null;
  // Anchor beyond the front of the selection ring so zooming leaves the figure clear.
  return { x: position.x, y: position.y + self.radius + 0.5 };
}
