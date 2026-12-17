import type { WorldQuality } from "../../render/quality.ts";

export const detailLevels = ["low","medium","high"] as const;

/** The index of the finest file wanted for a plot: 0 low, 1 medium, 2 high, 3 the generator's full delivery
 * (`ultra`, where a building has one). Until the settings carry an `ultra` tier of their own,
 * the top setting asks for it. */
export function buildingDetail(quality: WorldQuality, metres: number, eyeHeight: number): number {
  const cameraDetail = metres < 46 && eyeHeight < 30 ? 3 : metres < 80 ? 1 : 0;
  const finest = quality === "high" ? 3 : detailLevels.indexOf(quality);
  return Math.min(finest, cameraDetail);
}
