/** Radius of the Relay's feet, including the off-axis corners missed by its bounding box width. */
export const relayFootRadius = 1.506;

/** The millimetre covers rounding in the model table. Smaller bodies keep their authored silhouette. */
export function fitStructureFootprint(authoredRadius: number, collisionRadius: number): number {
  return Math.min(1, collisionRadius / (authoredRadius + 0.001));
}
