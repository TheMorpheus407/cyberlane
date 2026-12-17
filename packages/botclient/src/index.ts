// Bot interface, the default bots, and the builds of the league's comparison.
import type { Bot, BotFactory, BotInit } from "./api.ts";
import { BUILD_BOTS } from "./bots/builder.ts";
import { createDenier } from "./bots/denier.ts";
import { createJungler } from "./bots/jungler.ts";
import { createLaner } from "./bots/laner.ts";

export type { Bot, BotFactory, BotInit } from "./api.ts";
export { createDenier } from "./bots/denier.ts";
export { createJungler } from "./bots/jungler.ts";
export { createLaner } from "./bots/laner.ts";
export { BUILD_BOTS, createBuildBot, createDodgeOnly } from "./bots/builder.ts";
export type { BuildSpec } from "./builds.ts";
export { BUILDS, BUILD_NAMES, UPLINK } from "./builds.ts";
export { dodgeCommand } from "./dodge.ts";
export type { KitEntry, Tactic } from "./kit.ts";
export { castCommand } from "./kit.ts";
export type { OwnerStats, Play, Shape } from "./analyse.ts";
export { analyse } from "./analyse.ts";
export type { TacticState } from "./tactic.ts";
export { createTacticState, tacticCommand } from "./tactic.ts";
export type { Step } from "./shop.ts";
export { laneLine, pointAt, progressOf } from "./geometry.ts";

/** The default bots of the modes (M1): they buy Augments only. */
export const BOT_TYPES: Record<string, BotFactory> = {
  laner: createLaner,
  jungler: createJungler,
  denier: createDenier,
};

/** A bot by type: a default bot, or one of the builds (`BUILD_NAMES`). */
export function createBot(type: string, init: BotInit): Bot {
  const factory = BOT_TYPES[type] ?? BUILD_BOTS[type];
  if (!factory) {
    const known = Object.keys(BOT_TYPES).concat(Object.keys(BUILD_BOTS));
    throw new Error(`unknown bot type "${type}" (known: ${known.join(", ")})`);
  }
  return factory(init);
}
