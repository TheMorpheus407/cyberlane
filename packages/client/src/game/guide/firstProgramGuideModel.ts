import type { PlayerView } from "@cyberlane/protocol";

export type FirstProgramGuideState = "waiting" | "available" | "finished";

type Shopper = Pick<PlayerView["self"], "inBase" | "build">;

export function firstProgramGuideState(state: FirstProgramGuideState, self: Shopper): FirstProgramGuideState {
  return state === "finished" || !self.inBase || self.build.programs.length > 0 ? "finished" : "available";
}
