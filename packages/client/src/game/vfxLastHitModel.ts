import type { ViewEvent } from "@cyberlane/protocol";

type LastHit = Extract<ViewEvent, { type: "lastHit" }>;
type ScreenPoint = { x: number; y: number; visible: boolean };

export const LAST_HIT_CREDIT_HEIGHT = 1.35;

export function droneLastHitReward(event: LastHit): number | null {
  return event.kind === "drone" && !event.denied && event.credits > 0 ? event.credits : null;
}

export function lastHitCreditDestination(point: ScreenPoint | null, width: number, height: number): "world" | "balance" {
  return point?.visible && point.x >= 0 && point.x < width && point.y >= 0 && point.y < height ? "world" : "balance";
}
