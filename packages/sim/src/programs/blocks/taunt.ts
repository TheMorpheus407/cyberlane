// Taunt (cc.taunt): forces the target to walk toward and basic-attack the caster while unable to cast Programs.
import { controllable, liveUnit, ticksOf } from "../api.ts";
import { addStatus, ccTicks, hardControlTicks } from "../status.ts";
import type { BlockSpec } from "../types.ts";
import { appliedSeconds, lockShare, seconds } from "./common.ts";

export const ccTaunt: BlockSpec = {
  id: "cc.taunt",
  axis: "cc",
  tier: 2,
  category: "effect",
  status: "done",
  hostile: true,
  summary: "Forces the target to walk toward and basic-attack the caster, unable to cast Programs or issue orders.",
  note: "Subject to control fatigue and Control resilience; works on camp monsters (within camp leash, capped at 2 s) and the marching Wrecker mech (capped at 2 s); pit Wrecker and Relay are excluded. Counterplay: the caster takes the taunted unit's basic attacks (dangerous against weapon carries), and cleanse or spell shield negates it.",
  params: {
    seconds: seconds(0.25, 4, "Duration.", 1.5),
  },
  slots: {},
  resolve(rt, n, c, x) {
    const t = liveUnit(rt, c.targetId);
    if (!t || !controllable(t)) return;
    if (t.kind === "neutral" && t.campId < 0) return;
    let ticks = hardControlTicks(rt, x, n, t, ccTicks(t, ticksOf(rt, n.p.seconds as number)));
    if (t.kind === "neutral" || (t.kind === "drone" && t.subtype === "wrecker")) {
      ticks = Math.min(ticks, ticksOf(rt, 2));
    }
    addStatus(rt, x, n, t, "taunt", { value: 1, ticks, anchorId: x.ownerId });
  },
  value(pr, n, env) {
    return pr.k("tauntPerSecond") * appliedSeconds(pr, n.p.seconds as number, env);
  },
  lock(pr, n, env) {
    return lockShare(pr, env, n.p.seconds as number);
  },
  hold(pr, n, env) {
    return appliedSeconds(pr, n.p.seconds as number, env);
  },
};
