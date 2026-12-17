import type { Placement } from "./placements.ts";

export type Fixture = "amber" | "blue";

/** Spacing in metres keeps fixture density consistent around curved yards. */
export function fixturePlan(placements: Placement[]): Map<Placement, Fixture> {
  const result = new Map<Placement, Fixture>();
  let last: Placement | undefined;
  for (const p of placements) {
    if (p.part !== "wall_2m" && p.part !== "wall_4m") continue;
    const length = p.sx * (p.part === "wall_4m" ? 4 : 2);
    if (length < 0.38 || (last && Math.hypot(p.x - last.x, p.y - last.y) < 3.7)) continue;
    result.set(p, Math.floor(p.x * 0.2 + p.y * 0.3) % 4 === 0 ? "blue" : "amber");
    last = p;
  }
  return result;
}
