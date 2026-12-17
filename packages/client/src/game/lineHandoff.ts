// A release may fall between two filtered snapshots. Keep the warning until its
// first visible path, bounded by the actual command window of the match.
export function lineHandoff(tick: number, release: number, windowTicks: number, inFlight: boolean): boolean {
  return tick >= release && tick < release + windowTicks && !inFlight;
}
