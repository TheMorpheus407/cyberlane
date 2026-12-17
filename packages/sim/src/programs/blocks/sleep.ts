// Sleep (cc.sleep): full hard disable that breaks immediately on taking Integrity damage.
import { controllable, liveUnit, ticksOf } from "../api.ts";
import { addStatus, ccTicks, hardControlTicks } from "../status.ts";
import type { BlockSpec } from "../types.ts";
import { appliedSeconds, lockShare, seconds } from "./common.ts";

export const ccSleep: BlockSpec = {
  id: "cc.sleep",
  axis: "cc",
  tier: 2,
  category: "effect",
  status: "done",
  hostile: true,
  summary: "Puts the target to sleep (no movement, attacks or casts) until the duration ends or it takes Integrity damage.",
  note: "Subject to control fatigue and Control resilience. Counterplay: any Integrity damage (including stray Drones or DoT ticks) wakes the unit immediately; cleanse also removes it.",
  params: {
    seconds: seconds(0.5, 6, "Maximum sleep duration if undisturbed.", 3),
  },
  slots: {},
  resolve(rt, n, c, x) {
    const t = liveUnit(rt, c.targetId);
    if (!t || !controllable(t)) return;
    const ticks = hardControlTicks(rt, x, n, t, ccTicks(t, ticksOf(rt, n.p.seconds as number)));
    addStatus(rt, x, n, t, "sleep", { value: 1, ticks });
  },
  value(pr, n, env) {
    return pr.k("sleepPerSecond") * appliedSeconds(pr, n.p.seconds as number, env);
  },
  lock(pr, n, env) {
    return lockShare(pr, env, n.p.seconds as number);
  },
  hold(pr, n, env) {
    // Only holds for one follow-up burst before waking on damage, capped around 1.2 s of guaranteed follow-up.
    return Math.min(1.2, appliedSeconds(pr, n.p.seconds as number, env)) * 0.7;
  },
};
