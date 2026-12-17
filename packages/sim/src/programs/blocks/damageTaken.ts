// Reactive trigger (trg.on_damage_taken): fires on the enemy attacker whenever the owner takes damage from one of
// the named sources. Direct damage dealt by its children carries source kind "reflect" so two reactive Daemons
// cannot loop against each other.
import type { BlockSpec } from "../types.ts";
import { affectsFactor, armourFactor, deliver, reach, touchesWaves, unitSlot } from "./common.ts";

const INCOMING_SOURCES = ["basicAttack", "program", "daemon", "drone", "neutral"];

export const trgOnDamageTaken: BlockSpec = {
  id: "trg.on_damage_taken",
  axis: "trg",
  tier: 2,
  category: "trigger",
  status: "done",
  listens: "damageTaken",
  summary: "Fires on the enemy attacker whenever the owner takes damage from the named sources.",
  note: "Direct damage dealt inside this trigger uses source kind reflect and never fires trg.on_damage_taken again, so two thorns builds cannot loop. Structures never trigger it.",
  params: {
    sources: { kind: "set", values: INCOMING_SOURCES, def: ["basicAttack"], doc: "Incoming damage sources that fire this trigger." },
    side: { kind: "enum", values: ["enemy"], def: "enemy", doc: "Fires on enemy attackers." },
    affects: { kind: "set", values: ["operative", "drone", "neutral"], def: ["operative", "drone", "neutral"], doc: "Attacker classes that can be hit back." },
  },
  slots: { effects: unitSlot("what happens to the attacker; helpful effects (a shield, a heal) are the owner's", true) },
  price(pr, n, env) {
    const sources = n.p.sources as string[];
    const opFires =
      (sources.indexOf("basicAttack") >= 0 ? pr.k("incomingAttacksPerMinute") : 0) +
      (sources.indexOf("program") >= 0 ? pr.k("incomingProgramsPerMinute") : 0) +
      (sources.indexOf("daemon") >= 0 ? pr.k("incomingProgramsPerMinute") * 0.5 : 0);
    const waveFires =
      (sources.indexOf("drone") >= 0 ? pr.k("incomingWaveHitsPerMinute") : 0) +
      (sources.indexOf("neutral") >= 0 ? pr.k("incomingWaveHitsPerMinute") * 0.3 : 0);
    // Retaliation lands at any range with zero cast time even while controlled, and triggers far more times per
    // life on armoured frontliners that absorb sustained fire.
    const e = deliver(pr, n, env, reach(pr, pr.k("refRange")) * pr.k("targetedPremium") * Math.max(1, armourFactor(pr)), 1, 1);
    if (opFires <= 0 || affectsFactor(pr, n) <= 0) {
      e.w = 0;
      e.wFull = 0;
      e.n = 0;
    }
    e.pve = touchesWaves(n) && waveFires > 0 ? pr.k("droneValue") * (opFires > 0 ? waveFires / opFires : 1) : 0;
    e.siege = 0;
    return pr.slot(n, "effects", e);
  },
};
