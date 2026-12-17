// Polymorph (cc.polymorph): hexes the target — no attacks, no Program casts, and slowed while still able to walk.
import { controllable, liveUnit, ticksOf } from "../api.ts";
import { addStatus, ccTicks, hardControlTicks } from "../status.ts";
import type { BlockSpec } from "../types.ts";
import { appliedSeconds, lockShare, seconds } from "./common.ts";

export const ccPolymorph: BlockSpec = {
  id: "cc.polymorph",
  axis: "cc",
  tier: 2,
  category: "effect",
  status: "done",
  hostile: true,
  summary: "Hexes the target: prevents basic attacks and Program casts while slowing its movement.",
  note: "Subject to control fatigue and Control resilience. Counterplay: the target can still walk toward safety and dodge slow skillshots; cleanse and spell shield answer it.",
  params: {
    seconds: seconds(0.25, 4, "Duration.", 1.5),
    slowPct: { kind: "number", min: 0.1, max: 0.75, def: 0.4, unit: "share", doc: "Movement speed reduction while polymorphed." },
  },
  slots: {},
  resolve(rt, n, c, x) {
    const t = liveUnit(rt, c.targetId);
    if (!t || !controllable(t)) return;
    const ticks = hardControlTicks(rt, x, n, t, ccTicks(t, ticksOf(rt, n.p.seconds as number)));
    addStatus(rt, x, n, t, "polymorph", { value: n.p.slowPct as number, ticks });
  },
  value(pr, n, env) {
    const secs = appliedSeconds(pr, n.p.seconds as number, env);
    return (pr.k("polymorphPerSecond") + pr.k("slowPerSecond") * (n.p.slowPct as number) * 0.4) * secs;
  },
  lock(pr, n, env) {
    return 0.7 * (n.p.slowPct as number) * lockShare(pr, env, n.p.seconds as number);
  },
  hold(pr, n, env) {
    return 0.75 * appliedSeconds(pr, n.p.seconds as number, env);
  },
};
