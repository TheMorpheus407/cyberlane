// Cleanse (def.cleanse): removes hostile crowd control and optionally debuffs, with optional brief CC immunity.
import { controllable, liveUnit, ticksOf } from "../api.ts";
import { addStatus, cleanseStatuses } from "../status.ts";
import type { BlockSpec } from "../types.ts";
import { armourFactor, seconds } from "./common.ts";

export const defCleanse: BlockSpec = {
  id: "def.cleanse",
  axis: "def",
  tier: 2,
  category: "effect",
  status: "done",
  helpful: true,
  summary: "Immediately removes hostile crowd control (or all hostile debuffs) from the target, and may grant brief CC immunity.",
  note: "Self-usable while stunned, silenced or rooted. Counterplay: never removes knock-ups (cc.airborne), suppresses (cc.suppress) or stasis; once spent, follow-up control lands normally while it recharges.",
  params: {
    scope: { kind: "enum", values: ["cc", "all"], def: "cc", doc: "cc = crowd control only; all = also removes debuffs, DoTs, vulnerability, reveals and heal reduction." },
    immuneSeconds: seconds(0, 3, "Optional crowd-control immunity after cleansing.", 0),
  },
  slots: {},
  resolve(rt, n, c, x) {
    const t = liveUnit(rt, c.targetId);
    if (!t || !controllable(t)) return;
    cleanseStatuses(rt, t, n.p.scope as "cc" | "all");
    const imm = n.p.immuneSeconds as number;
    if (imm > 0) {
      addStatus(rt, x, n, t, "cc_immune", { value: 1, ticks: ticksOf(rt, imm) });
    }
  },
  value(pr, n) {
    const allBonus = n.p.scope === "all" ? pr.k("cleanseAllBonus") : 0;
    const imm = (n.p.immuneSeconds as number) * pr.k("cleanseImmunePerSecond");
    return (pr.k("cleanseBase") + allBonus + imm) * armourFactor(pr);
  },
};
