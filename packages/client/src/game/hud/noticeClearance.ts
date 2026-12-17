import type { ScreenBounds } from "./transientLayoutModel.ts";

// World labels end at their anchor. Keep their full box below the scoreboard and its notice stack.
export function clearHeader(x: number, y: number, halfWidth: number, height: number, bounds: ScreenBounds | null): number {
  if (!bounds || y < 0 || x + halfWidth < bounds.left || x - halfWidth > bounds.right) return y;
  return Math.max(y, bounds.bottom + height + 6);
}
