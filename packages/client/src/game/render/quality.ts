import { classifyRenderer } from "./rendererInfo.ts";

export const WORLD_QUALITIES = ["low", "medium", "high"] as const;
export type WorldQuality = typeof WORLD_QUALITIES[number];
export type QualityPreference = WorldQuality | "auto";

export function qualityPreference(value: unknown): QualityPreference {
  return WORLD_QUALITIES.find(q => q === value) ?? "auto";
}

/** The tier a match draws at: the player's choice, or on automatic the one that fits the renderer (rendererInfo.ts). */
export function worldQuality(preference: QualityPreference, adapter: string): WorldQuality {
  return preference !== "auto" ? preference : classifyRenderer(adapter).tier;
}
