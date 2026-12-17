import type { WorldQuality } from "../render/quality.ts";
import { MODEL_TIERS, modelTier } from "./modelTier.ts";

/** A street prop's files from the coarsest to the one its setting ends on (art/world/gen/furniture/<prop>-<tier>.glb). */
export function propFiles(prop: string, quality: WorldQuality): string[] {
  return MODEL_TIERS.slice(0, MODEL_TIERS.indexOf(modelTier(quality)) + 1).map(tier => `${prop}-${tier}.glb`);
}
