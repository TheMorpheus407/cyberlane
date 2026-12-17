// Break (cc.break): suspends the target Operative's passive Programs (Daemons) for a duration (spec v3 section 7).
import { controllable, liveUnit, ticksOf } from "../api.ts";
import { addStatus, ccTicks } from "../status.ts";
import type { BlockSpec } from "../types.ts";
import { appliedSeconds, seconds } from "./common.ts";

export const ccBreak: BlockSpec = {
  id: "cc.break",
  axis: "cc",
  tier: 2,
  category: "effect",
  status: "done",
  hostile: true,
  summary: "Suspends the target Operative's passive Programs (Daemons): triggers do not fire and standing passive bonuses pause.",
  note: "Reduced by Control resilience (spec v3 section 7). Counterplay: active Programs, basic attacks and body Augments keep working normally; cleanse removes Break immediately.",
  params: {
    seconds: seconds(0.5, 10, "Duration.", 3),
  },
  slots: {},
  resolve(rt, n, c, x) {
    const t = liveUnit(rt, c.targetId);
    if (!t || !controllable(t)) return;
    addStatus(rt, x, n, t, "break", { value: 1, ticks: ccTicks(t, ticksOf(rt, n.p.seconds as number)) });
  },
  value(pr, n, env) {
    return pr.k("breakPerSecond") * appliedSeconds(pr, n.p.seconds as number, env);
  },
};
