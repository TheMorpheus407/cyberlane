// Denier: plays like the Laner and additionally finishes its own low Drones (attack with allowOwn), so that the
// enemy receives only the reduced share for them.
import type { Bot, BotInit } from "../api.ts";
import { createBrain } from "../brain.ts";
import { homeLogic } from "../home.ts";
import { laneField } from "../lane.ts";
import { objectiveField } from "../objectives.ts";

export function createDenier(init: BotInit): Bot {
  const brain = createBrain(init, true);
  return {
    onWindow(view) {
      if (view.winner !== null) return [];
      return homeLogic(brain, view) ?? objectiveField(brain, view, "lane") ?? laneField(brain, view);
    },
  };
}
