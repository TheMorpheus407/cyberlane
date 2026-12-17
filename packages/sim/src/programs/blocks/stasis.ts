// Stasis (def.stasis): invulnerable and untargetable for a duration, unable to act or move.
import { controllable, liveUnit, ticksOf } from "../api.ts";
import { clearOrder } from "../../systems/orders.ts";
import { addStatus } from "../status.ts";
import type { BlockSpec } from "../types.ts";
import { armourFactor, seconds } from "./common.ts";

export const defStasis: BlockSpec = {
  id: "def.stasis",
  axis: "def",
  tier: 2,
  category: "effect",
  status: "done",
  helpful: true,
  summary: "Locks the unit in golden stasis: invulnerable and untargetable, unable to move, attack or cast.",
  note: "Drops in-flight homing projectiles and cancels active casts, channels and displacements. Counterplay: immobilises the unit in a known spot for the full duration, letting enemies surround it and time traps, zones or skillshots for the exact tick it ends.",
  params: {
    seconds: seconds(0.5, 5, "Duration.", 2.5),
  },
  slots: {},
  resolve(rt, n, c, x) {
    const t = liveUnit(rt, c.targetId);
    if (!t || !controllable(t)) return;
    t.dispTicks = 0;
    clearOrder(t);
    addStatus(rt, x, n, t, "stasis", { value: 1, ticks: ticksOf(rt, n.p.seconds as number) });
  },
  value(pr, n, env) {
    const secs = n.p.seconds as number;
    pr.addUptime("immune", secs * 0.75, env);
    // Reactive defence priced as if always timed perfectly (spec v3 section 8).
    return (pr.k("stasisBase") + pr.k("stasisPerSecond") * secs) * armourFactor(pr);
  },
};
