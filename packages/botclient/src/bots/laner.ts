// Laner: walks its lane, last-hits, fights, attacks structures behind its Drones, goes home when low, buys Augments.
import type { Bot, BotInit } from "../api.ts";
import { createBrain } from "../brain.ts";
import { homeLogic } from "../home.ts";
import { laneField } from "../lane.ts";
import { objectiveField } from "../objectives.ts";

export function createLaner(init: BotInit): Bot {
  const brain = createBrain(init, false);
  return {
    onWindow(view) {
      if (view.winner !== null) return [];
      return homeLogic(brain, view) ?? objectiveField(brain, view, "lane") ?? laneField(brain, view);
    },
  };
}
