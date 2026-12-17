// QualityPreference, WorldQuality (with WORLD_QUALITIES) of packages/client/src/game/render/quality.ts: the part of that file that is plain logic,
// lifted out for the port by port/client/lift.ts (port/client/decisions.tsv). Generated; the browser client does not import it.

export const WORLD_QUALITIES = ["low", "medium", "high"] as const;

export type WorldQuality = typeof WORLD_QUALITIES[number];

export type QualityPreference = WorldQuality | "auto";
