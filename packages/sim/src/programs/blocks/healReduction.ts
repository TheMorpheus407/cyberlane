// Healing reduction (st.heal_reduction): reduces incoming Integrity heals, life drain and natural regeneration
// by a share for a duration.
// Counterplay: base fountain regeneration is unaffected; shields are unaffected; `def.cleanse` (scope `all`) removes it.
import { controllable, liveUnit } from "../api.ts";
import { addStatus } from "../status.ts";
import type { BlockSpec } from "../types.ts";
import { appliedSeconds, holdTicks, seconds } from "./common.ts";

export const stHealReduction: BlockSpec = {
  id: "st.heal_reduction",
  axis: "st",
  tier: 2,
  category: "effect",
  status: "done",
  hostile: true,
  sustainable: true,
  summary: "Cuts Integrity healing, life drain and natural regeneration on the target by a share for a duration.",
  note: "Counterplay: shields and base fountain regeneration are unaffected; `def.cleanse` (scope `all`) clears it. Multiple reductions do not stack: the strongest applies (capped at 85%).",
  params: {
    pct: { kind: "number", min: 0.1, max: 0.8, def: 0.4, unit: "share", doc: "Share of healing removed (0.4 = 40% less healing)." },
    seconds: seconds(1, 15, "Duration.", 4),
  },
  slots: {},
  resolve(rt, n, c, x) {
    const t = liveUnit(rt, c.targetId);
    if (!t || !controllable(t)) return;
    addStatus(rt, x, n, t, "heal_reduction", { value: n.p.pct as number, ticks: holdTicks(rt, c, n.p.seconds as number) });
  },
  value(pr, n, env) {
    return pr.k("healReductionPerSecond") * (n.p.pct as number) * appliedSeconds(pr, n.p.seconds as number, env);
  },
};
