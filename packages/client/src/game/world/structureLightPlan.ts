import type { StructureView } from "@cyberlane/sim";

type LightSource = Pick<StructureView, "x" | "y" | "kind" | "status" | "visible" | "team" | "vulnerable">;

const RANGE = 27;

/** The standing, visible structures within sight of a point, nearest first. */
export function structureLightsNear(sources: readonly LightSource[], x: number, y: number): LightSource[] {
  const distance = (source: LightSource): number => (source.x - x) ** 2 + (source.y - y) ** 2;
  return sources
    .filter(source => source.status === "up" && source.visible && distance(source) < RANGE * RANGE)
    .sort((a, b) => distance(a) - distance(b));
}
