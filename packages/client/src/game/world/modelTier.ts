import type { WorldQuality } from "../render/quality.ts";

/** Lowest first. `ultra` is the generator's delivery: the full mesh and every map as it arrived. */
export const MODEL_TIERS = ["low", "medium", "high", "ultra"] as const;
export type ModelTier = typeof MODEL_TIERS[number];

/**
 * The model tier a match draws its street kit and props in. The settings know three qualities until the graphics
 * menu names the model tier itself; the top one draws the delivery.
 */
export function modelTier(quality: WorldQuality): ModelTier {
  return quality === "high" ? "ultra" : quality;
}

/** `street_bike-ultra` is the ultra file of `street_bike`; a name without a tier is the file of every tier. */
export function tierOfFile(stem: string): { part: string; tier: ModelTier | null } {
  for (const tier of MODEL_TIERS) {
    if (stem.endsWith("-" + tier)) return { part: stem.slice(0, -tier.length - 1), tier };
  }
  return { part: stem, tier: null };
}

/**
 * The tier a part is drawn in when it was not delivered in the one asked for: the next lower one that exists (a
 * weaker machine must never get more than it asked for), else the next higher one. Null when the part has no tiers.
 */
export function nearestTier(has: ReadonlySet<ModelTier>, wanted: ModelTier): ModelTier | null {
  const at = MODEL_TIERS.indexOf(wanted);
  for (let i = at; i >= 0; i--) if (has.has(MODEL_TIERS[i])) return MODEL_TIERS[i];
  for (let i = at + 1; i < MODEL_TIERS.length; i++) if (has.has(MODEL_TIERS[i])) return MODEL_TIERS[i];
  return null;
}

/** One file per part out of a directory's files (stem -> value): the wanted tier or its nearest, else the untiered file. */
export function tieredFiles<T>(files: Readonly<Record<string, T>>, wanted: ModelTier): Record<string, T> {
  const tiers = new Map<string, Set<ModelTier>>();
  const out: Record<string, T> = {};
  for (const stem of Object.keys(files)) {
    const { part, tier } = tierOfFile(stem);
    if (!tier) out[stem] = files[stem];
    else if (tiers.has(part)) tiers.get(part)!.add(tier);
    else tiers.set(part, new Set([tier]));
  }
  for (const [part, has] of tiers) {
    const tier = nearestTier(has, wanted);
    if (tier) out[part] = files[`${part}-${tier}`];
  }
  return out;
}
