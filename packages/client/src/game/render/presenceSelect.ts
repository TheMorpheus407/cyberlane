// Which of the things standing on the road get one of the road shader's slots.

export const MAX_PRESENCE = 40;

export interface Presence {
  x: number;
  z: number;
  /** Footprint radius in metres. */
  radius: number;
  /** Operatives outrank Drones when there are more bodies than slots. */
  weight: number;
  /** A zone or telegraph on the ground instead of a body: the road is quietened inside it, nothing more. */
  zone: boolean;
}

/** The entries that get a slot: nearest to the camera's focus first, heavier ones preferred at equal distance. */
export function selectPresence(all: readonly Presence[], focusX: number, focusZ: number, limit = MAX_PRESENCE): Presence[] {
  if (all.length <= limit) return [...all];
  const score = (p: Presence): number => Math.hypot(p.x - focusX, p.z - focusZ) / p.weight;
  return [...all].sort((a, b) => score(a) - score(b)).slice(0, limit);
}
