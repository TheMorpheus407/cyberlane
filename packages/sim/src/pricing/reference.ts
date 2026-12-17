// The reference model of dodging that the price function is built on (docs/architecture.md, section 6), as a
// function of plain numbers, so that bots and tests can ask the same question the price function asks.

/**
 * Distance within which a travelling shot cannot be walked out of.
 *
 * A target of radius `targetRadius` standing in the middle of the path needs (width / 2 + targetRadius) /
 * targetSpeed to step out. It learns of the shot when the wind-up starts and can act `reaction` seconds later;
 * the shot arrives after windUp + distance / shotSpeed. So it is hit wherever
 * distance <= shotSpeed * ((width / 2 + targetRadius) / targetSpeed + reaction - windUp).
 */
export function safeDistance(shotSpeed: number, width: number, windUp: number, targetRadius: number, targetSpeed: number, reaction: number): number {
  return Math.max(0, shotSpeed * ((width / 2 + targetRadius) / targetSpeed + reaction - windUp));
}
