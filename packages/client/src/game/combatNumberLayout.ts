import { clearOfTransients, type ScreenBounds } from "./hud/transientLayoutModel.ts";

export function numberBounds(cx: number, cy: number, halfWidth: number, halfHeight: number): ScreenBounds {
  return { left: cx - halfWidth, right: cx + halfWidth, top: cy - halfHeight, bottom: cy + halfHeight };
}

// Prefer columns close to the target's centre and rows strictly above its bar before widening
// sideways, never dropping downward into character bodies or ground rings.
export function placeNumber(x: number, y: number, side: number, halfWidth: number, obstacles: ScreenBounds[], width: number, height: number) {
  for (const reach of [0, 14, 34, 60]) {
    for (const offsetY of [-52, -78, -104, -26, 0]) {
      const signs = reach === 0 ? [0] : [side, -side];
      for (const sign of signs) {
        const cx = x + sign * (reach === 0 ? 0 : halfWidth + reach);
        const cy = y + offsetY;
        const box = numberBounds(cx, cy, halfWidth, 13);
        if (box.left < 2 || box.right > width - 2 || box.top < 2 || box.bottom > height - 2) continue;
        if (clearOfTransients({ ...box, top: box.top - numberRise(800) }, obstacles)) return { x: cx, y: cy, box };
      }
    }
  }
  return null;
}

/**
 * A number that would lie over a fixed panel of the HUD is shown beside it: below a panel in the upper half of the
 * screen (the scoreboard), above one in the lower half. Returns the vertical centre to use.
 */
export function clearOfPanels(x: number, y: number, halfWidth: number, halfHeight: number, panels: readonly ScreenBounds[], height: number): number {
  for (const p of panels) {
    if (x + halfWidth <= p.left || x - halfWidth >= p.right || y + halfHeight <= p.top || y - halfHeight >= p.bottom) continue;
    y = (p.top + p.bottom) / 2 < height / 2 ? p.bottom + halfHeight + 2 : p.top - halfHeight - 2;
  }
  return y;
}

export function numberRise(ageMs: number): number {
  const progress = Math.max(0, Math.min(1, ageMs / 800));
  return 18 * (1 - (1 - progress) ** 2);
}
