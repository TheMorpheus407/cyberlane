// A bot that plays one of the builds: it shops by the build's opening, plays its lane like the Laner, casts its
// Programs and, if the build says so, dodges. Casting follows the generic tactic (tactic.ts), which reads the
// definitions; a build with `tactic: "kit"` uses its hand-written kit instead (kit.ts), kept for comparison.
import type { Command } from "@cyberlane/sim";
import type { Bot, BotFactory, BotInit } from "../api.ts";
import { createBrain } from "../brain.ts";
import type { BuildSpec } from "../builds.ts";
import { BUILDS } from "../builds.ts";
import { dodgeCommand } from "../dodge.ts";
import { homeLogic } from "../home.ts";
import { castCommand, track, withCast } from "../kit.ts";
import { laneField } from "../lane.ts";
import { objectiveField } from "../objectives.ts";
import { createTacticState, tacticCommand } from "../tactic.ts";

export function createBuildBot(spec: BuildSpec): BotFactory {
  return (init: BotInit): Bot => {
    const brain = createBrain(init, false, spec.opening, spec.plans);
    // The build's own way home, or the Uplink every Operative holds where that switch is on.
    const uplink = spec.uplink ?? brain.uplink;
    brain.uplink = uplink;
    const tactic = createTacticState(uplink);
    const byKit = spec.tactic === "kit";
    return {
      onWindow(view) {
        if (view.winner !== null) return [];
        track(brain, view);
        let commands = homeLogic(brain, view) ?? objectiveField(brain, view, "lane") ?? laneField(brain, view);
        // A channel of its own choosing: the bot stands still for it unless it has to leave.
        const casting = view.self.casting;
        if (casting !== null && casting.kind === "channel" && casting.program !== uplink && brain.mode === "field") {
          commands = commands.filter((c) => c.type === "commit");
          brain.lastKey = "";
        }
        if (spec.dodge) {
          const step = dodgeCommand(brain, view);
          if (step !== null) {
            // Stepping out comes first: it replaces whatever the bot wanted to do with its feet and its weapon.
            // The lane logic forgets what it last sent, so that it sends its order again once the danger is over.
            brain.lastKey = "";
            const out: Command[] = [];
            for (const c of commands) if (c.type === "commit") out.push(c);
            out.push(step);
            return out;
          }
        }
        const cast = byKit ? castCommand(brain, view, spec.kit) : tacticCommand(brain, view, tactic);
        if (cast !== null) brain.lastKey = "";
        return withCast(commands, cast);
      },
    };
  };
}

/**
 * A bot that does nothing but step out of what it sees coming. It is the dodging target of the reference model
 * on its own, without a lane to play: tests and tools use it to measure what can be dodged.
 */
export function createDodgeOnly(init: BotInit): Bot {
  const brain = createBrain(init, false);
  // The reference model itself: it leaves whatever it can, without asking what staying would cost.
  brain.dodgeAll = true;
  return {
    onWindow(view) {
      if (view.winner !== null) return [];
      const step = dodgeCommand(brain, view);
      return step === null ? [] : [step];
    },
  };
}

/**
 * One factory per build of the comparison, by name. `<name>.kit` is the same build cast by its hand-written kit
 * instead of the generic tactic: the league uses the pair to check that the generic tactic plays no worse.
 */
export const BUILD_BOTS: Record<string, BotFactory> = {};
for (const name of Object.keys(BUILDS)) {
  BUILD_BOTS[name] = createBuildBot(BUILDS[name]);
  if (BUILDS[name].kit.length > 0) BUILD_BOTS[name + ".kit"] = createBuildBot({ ...BUILDS[name], tactic: "kit" });
}
