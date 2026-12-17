// Untargetability (def.untargetable): cannot be targeted or newly hit by attacks, skillshots or areas, and disjoints homing shots.
import { controllable, liveUnit, ticksOf } from "../api.ts";
import { addStatus } from "../status.ts";
import type { BlockSpec } from "../types.ts";
import { armourFactor, seconds } from "./common.ts";

export const defUntargetable: BlockSpec = {
  id: "def.untargetable",
  axis: "def",
  tier: 2,
  category: "effect",
  status: "done",
  helpful: true,
  summary: "Makes the unit untargetable: drops in-flight homing projectiles and evades new attacks, skillshots and areas.",
  note: "Counterplay: damage over time and tethers already attached before activation still tick; enemies track the unit's position and punish the moment untargetability expires.",
  params: {
    seconds: seconds(0.25, 4, "Duration.", 1),
  },
  slots: {},
  resolve(rt, n, c, x) {
    const t = liveUnit(rt, c.targetId);
    if (!t || !controllable(t)) return;
    addStatus(rt, x, n, t, "untargetable", { value: 1, ticks: ticksOf(rt, n.p.seconds as number) });
  },
  value(pr, n, env) {
    const secs = n.p.seconds as number;
    pr.addUptime("immune", secs * 0.85, env);
    return (pr.k("untargetableBase") + pr.k("untargetablePerSecond") * secs) * armourFactor(pr);
  },
};
