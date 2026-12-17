import type { BotStyle } from "@cyberlane/protocol";
import type { MatchContext, World } from "@cyberlane/sim";

export interface DistrictMatch {
  readonly ctx: MatchContext;
  readonly world: World;
  readonly seats: ReadonlyArray<{ kind: "human" } | { kind: "bot"; bot: string; lane: string }>;
  readonly window: number;
  readonly running: boolean;
  advance(ticks: number): void;
  stop(): void;
}

export function startDistrictRoom(options: {
  style: BotStyle;
  seed: number;
  humanSeat: number;
  active: boolean;
  onBoundary?: (match: DistrictMatch) => void;
  onError: (line: string) => void;
}): DistrictMatch;
