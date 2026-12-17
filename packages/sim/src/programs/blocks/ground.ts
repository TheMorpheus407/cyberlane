// Ground (cc.ground): prevents all mobility Programs (dash, leap, blink, teleport, grapple, swap, portal).
import { controllable, liveUnit } from "../api.ts";
import { addStatus, ccTicks } from "../status.ts";
import type { BlockSpec } from "../types.ts";
import { appliedSeconds, holdTicks, seconds } from "./common.ts";

export const ccGround: BlockSpec = {
  id: "cc.ground",
  axis: "cc",
  tier: 2,
  category: "effect",
  status: "done",
  hostile: true,
  sustainable: true,
  summary: "Prevents the target from casting any mobility Program (dash, leap, blink, teleport, grapple, swap or portal).",
  note: "Reduced by Control resilience. Counterplay: the unit can still walk, attack and cast non-mobility defensive or offensive Programs, and cleanse removes it.",
  params: {
    seconds: seconds(0.5, 8, "Duration.", 2.5),
  },
  slots: {},
  resolve(rt, n, c, x) {
    const t = liveUnit(rt, c.targetId);
    if (!t || !controllable(t)) return;
    addStatus(rt, x, n, t, "ground", { value: 1, ticks: ccTicks(t, holdTicks(rt, c, n.p.seconds as number)) });
  },
  value(pr, n, env) {
    return pr.k("groundPerSecond") * appliedSeconds(pr, n.p.seconds as number, env);
  },
  lock(pr, n, env) {
    const need = env !== undefined && env.every > 0 ? env.every : pr.k("lockSeconds");
    return 0.35 * Math.min(1, (n.p.seconds as number) / need);
  },
};
