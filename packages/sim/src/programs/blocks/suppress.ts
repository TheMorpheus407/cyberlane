// Suppress (cc.suppress): un-cleansable hard disable ignoring Control resilience; still subject to control fatigue.
import { controllable, liveUnit, ticksOf } from "../api.ts";
import { addStatus, hardControlTicks } from "../status.ts";
import type { BlockSpec } from "../types.ts";
import { appliedSeconds, lockShare, seconds } from "./common.ts";

export const ccSuppress: BlockSpec = {
  id: "cc.suppress",
  axis: "cc",
  tier: 3,
  category: "effect",
  status: "done",
  hostile: true,
  summary: "Locks the target down completely: cannot move, attack, cast or self-cleanse, and ignores Control resilience.",
  note: "Subject to control fatigue on chains. Counterplay: spell shield or untargetability blocks it before it lands, and allies can interrupt the caster or protect the victim.",
  params: {
    seconds: seconds(0.25, 3.5, "Duration.", 1.5),
  },
  slots: {},
  resolve(rt, n, c, x) {
    const t = liveUnit(rt, c.targetId);
    if (!t || !controllable(t)) return;
    // Ignores resilience (ccTicks), still respects team control fatigue (hardControlTicks).
    const ticks = hardControlTicks(rt, x, n, t, ticksOf(rt, n.p.seconds as number));
    addStatus(rt, x, n, t, "suppress", { value: 1, ticks });
  },
  value(pr, n, env) {
    return pr.k("suppressPerSecond") * appliedSeconds(pr, n.p.seconds as number, env);
  },
  lock(pr, n, env) {
    return lockShare(pr, env, n.p.seconds as number);
  },
  hold(pr, n, env) {
    return 1.15 * appliedSeconds(pr, n.p.seconds as number, env);
  },
};
