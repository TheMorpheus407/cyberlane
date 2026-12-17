// Browser side of the Program icons: URLs of the round16 tiles (Vite bundles every tile under art/icons) and the
// CSS filter that shifts a tile from the accent colour it is drawn in to the colour of a damage type. Colours come
// from content/program-icons.json through focus.ts; which tile a Program shows is decided there too.
import type { DamageType } from "@cyberlane/sim";
import type { IconSet } from "./focus.ts";
import { PROGRAM_ICONS, parseTile, tintColour } from "./focus.ts";

const TILES = import.meta.glob("../../../../art/icons/round16/tiles/*/*.png", { eager: true, query: "?url", import: "default" });
const PREFIX = "../../../../art/icons/round16/tiles/";

function tilePath(set: IconSet, tile: number): string {
  return `${PREFIX}${set}/${tile < 10 ? "0" : ""}${tile}.png`;
}

/** URL of a tile; an unknown tile gives the fallback tile of the mapping. */
export function iconUrl(set: IconSet, tile: number): string {
  const url = TILES[tilePath(set, tile)];
  if (url !== undefined) return url;
  const f = parseTile(PROGRAM_ICONS.fallback);
  return TILES[tilePath(f.set, f.tile)] ?? "";
}

interface Hsl {
  h: number;
  s: number;
  l: number;
}

function hsl(hex: string): Hsl | null {
  const m = /^#([0-9a-f]{6})$/i.exec(hex);
  if (!m) return null;
  const v = parseInt(m[1], 16);
  const r = ((v >> 16) & 255) / 255;
  const g = ((v >> 8) & 255) / 255;
  const b = (v & 255) / 255;
  const max = Math.max(r, g, b);
  const min = Math.min(r, g, b);
  const l = (max + min) / 2;
  const d = max - min;
  if (d === 0) return { h: 0, s: 0, l };
  const s = d / (1 - Math.abs(2 * l - 1));
  let h = max === r ? ((g - b) / d) % 6 : max === g ? (b - r) / d + 2 : (r - g) / d + 4;
  h *= 60;
  return { h: h < 0 ? h + 360 : h, s, l };
}

function round2(v: number): number {
  return Math.round(v * 100) / 100;
}

/**
 * CSS `filter` that recolours a tile to the damage type's tint: a hue rotation from the tiles' accent colour, a
 * saturation and a brightness ratio. "none" when the tint equals the accent colour or is missing.
 */
export function iconTintFilter(damageType: DamageType | null): string {
  const target = tintColour(damageType);
  const from = hsl(PROGRAM_ICONS.base);
  const to = target ? hsl(target) : null;
  if (!from || !to || target?.toLowerCase() === PROGRAM_ICONS.base.toLowerCase()) return "none";
  let turn = to.h - from.h;
  if (turn > 180) turn -= 360;
  if (turn <= -180) turn += 360;
  const saturate = from.s > 0 ? Math.min(3, Math.max(0, to.s / from.s)) : 1;
  const brightness = from.l > 0 ? Math.min(1.3, Math.max(0.8, to.l / from.l)) : 1;
  return `hue-rotate(${Math.round(turn)}deg) saturate(${round2(saturate)}) brightness(${round2(brightness)})`;
}
