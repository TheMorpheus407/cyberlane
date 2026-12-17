// Health floor (def.health_floor): prevents Integrity from falling below a minimum share while active.
import { controllable, liveUnit, ticksOf } from "../api.ts";
import { addStatus } from "../status.ts";
import type { BlockSpec } from "../types.ts";
import { armourFactor, seconds } from "./common.ts";

export const defHealthFloor: BlockSpec = {
  id: "def.health_floor",
  axis: "def",
  tier: 3,
  category: "effect",
  status: "done",
  helpful: true,
  summary: "Prevents the unit's Integrity from dropping below a minimum share (at least 1 Integrity), even against executes.",
  note: "Counterplay: the target still takes damage down to the floor and remains fully vulnerable to all crowd control; kite, stun or apply damage over time to finish it the instant the floor expires.",
  params: {
    minPct: { kind: "number", min: 0.01, max: 0.35, def: 0.05, unit: "share", doc: "Minimum share of maximum Integrity preserved while active." },
    seconds: seconds(1, 8, "Duration.", 3),
  },
  slots: {},
  resolve(rt, n, c, x) {
    const t = liveUnit(rt, c.targetId);
    if (!t || !controllable(t)) return;
    addStatus(rt, x, n, t, "health_floor", { value: n.p.minPct as number, ticks: ticksOf(rt, n.p.seconds as number) });
  },
  value(pr, n, env) {
    const secs = n.p.seconds as number;
    const minPct = n.p.minPct as number;
    pr.addUptime("immune", secs * 0.95, env);
    const offenceScale = 1 + (pr.stats.weaponPower * pr.stats.fireRate) / 120;
    return (pr.k("healthFloorBase") + pr.k("healthFloorPerSecond") * secs * (1 + minPct * 1.5)) * armourFactor(pr) * Math.min(2.2, offenceScale * 0.5 + 0.5);
  },
};
