// Spell shield (def.spell_shield): blocks the next hostile Program activation(s) hitting the unit.
import { controllable, liveUnit } from "../api.ts";
import { addStatus } from "../status.ts";
import type { BlockSpec } from "../types.ts";
import { armourFactor, holdTicks, seconds } from "./common.ts";

export const defSpellShield: BlockSpec = {
  id: "def.spell_shield",
  axis: "def",
  tier: 2,
  category: "effect",
  status: "done",
  helpful: true,
  sustainable: true,
  summary: "Blocks the next hostile Program or Daemon activation(s) hitting the unit for a duration.",
  note: "One charge negates every effect of a single hostile activation landing on the unit (both damage and crowd control). Counterplay: basic attacks do not consume it, so strip the shield with a low-cost poke Program before committing hard control or burst, or wait out its window.",
  params: {
    charges: { kind: "number", min: 1, max: 3, integer: true, def: 1, unit: "", doc: "Hostile Program activations negated before the shield breaks." },
    seconds: seconds(0.5, 15, "Duration.", 3),
  },
  slots: {},
  resolve(rt, n, c, x) {
    const t = liveUnit(rt, c.targetId);
    if (!t || !controllable(t)) return;
    addStatus(rt, x, n, t, "spell_shield", {
      value: n.p.charges as number,
      ticks: holdTicks(rt, c, n.p.seconds as number),
    });
  },
  value(pr, n) {
    const charges = n.p.charges as number;
    const secs = n.p.seconds as number;
    // Priced as if always timed perfectly (spec v3 section 8); longer windows cover more of a fight.
    const window = pr.sustained ? 1 : 0.65 + 0.35 * Math.min(1, secs / 4);
    const uses = pr.sustained ? pr.k("fightsPerMinute") : 1;
    return pr.k("spellShieldValue") * charges * window * uses * armourFactor(pr);
  },
};
