import type { EntityView, PlayerView, ViewEvent } from "@cyberlane/protocol";
import type { EntityState } from "./timeline.ts";

interface Sample {
  tick: number;
  entities: ReadonlyArray<Pick<EntityView, "id" | "kind" | "subtype" | "sourceId" | "targetId" | "x" | "y" | "radius"> & { program?: string | null }>;
  structures: ReadonlyArray<{ id: number; x: number; y: number; radius: number }>;
  events: readonly ViewEvent[];
}

interface Approach {
  start: number; end: number;
  x: number; y: number;
  dx: number; dy: number;
}

// Two consecutive snapshots bracket a disappearance. The damage tick can be anywhere
// between them, including several rendered frames before the empty snapshot takes over.
export function finalApproaches(a: Sample, b: Sample): Map<number, Approach> {
  const approaches = new Map<number, Approach>();
  for (const event of b.events) {
    if (event.type !== "damage" || event.attacker === null || event.tick < a.tick) continue;
    if (event.sourceKind !== "program" && event.sourceKind !== "basicAttack" && event.sourceKind !== "drone" && event.sourceKind !== "structure") continue;
    const target = b.entities.find(e => e.id === event.target) ?? b.structures.find(e => e.id === event.target) ?? a.entities.find(e => e.id === event.target);
    if (!target) continue;
    let closest = Infinity;
    let shot;
    for (const e of a.entities) {
      if (e.kind !== "projectile" || e.sourceId !== event.attacker || (event.sourceKind === "program" ? !event.program || e.program !== event.program : e.subtype !== "basic" || e.targetId !== event.target) || approaches.has(e.id)) continue;
      const distance = Math.hypot(target.x - e.x, target.y - e.y);
      if (distance >= closest || b.entities.some(next => next.id === e.id)) continue;
      closest = distance;
      shot = e;
    }
    if (!shot) continue;
    const fraction = Math.max(0, 1 - target.radius * 0.78 / Math.max(closest, 0.001));
    approaches.set(shot.id, { start: a.tick, end: event.tick, x: shot.x, y: shot.y, dx: (target.x - shot.x) * fraction, dy: (target.y - shot.y) * fraction });
  }
  return approaches;
}

export class ShotContacts {
  private readonly bySnapshot = new WeakMap<PlayerView, Map<number, Approach>>();

  observe(previous: PlayerView | null, view: PlayerView): void {
    if (previous) this.bySnapshot.set(view, finalApproaches(previous, view));
  }

  sample(state: EntityState, later: PlayerView | null, tick: number): EntityState | null {
    const path = later && this.bySnapshot.get(later)?.get(state.e.id);
    if (!path) return state;
    if (tick >= path.end) return null;
    const t = Math.max(0, (tick - path.start) / (path.end - path.start));
    return { ...state, x: path.x + path.dx * t, y: path.y + path.dy * t };
  }
}
