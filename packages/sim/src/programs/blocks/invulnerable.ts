// Invulnerability (def.invulnerable): blocks all incoming damage while allowing movement, attacks and casts.
import { controllable, liveUnit, ticksOf } from "../api.ts";
import { addStatus } from "../status.ts";
import type { BlockSpec } from "../types.ts";
import { armourFactor, seconds } from "./common.ts";

export const defInvulnerable: BlockSpec = {
  id: "def.invulnerable",
  axis: "def",
  tier: 3,
  category: "effect",
  status: "done",
  helpful: true,
  summary: "Prevents all incoming damage (including Override and executes) while the unit remains free to move and fight.",
  note: "Counterplay: crowd control, slows, silences, roots and knockbacks still apply normally during invulnerability, letting enemies lock down or disengage until the window ends.",
  params: {
    seconds: seconds(0.25, 5, "Duration.", 1.5),
  },
  slots: {},
  resolve(rt, n, c, x) {
    const t = liveUnit(rt, c.targetId);
    if (!t || !controllable(t)) return;
    addStatus(rt, x, n, t, "invulnerable", { value: 1, ticks: ticksOf(rt, n.p.seconds as number) });
  },
  value(pr, n, env) {
    const secs = n.p.seconds as number;
    pr.addUptime("immune", secs, env);
    // Scales with both durability and offensive output: an invulnerable carry keeps attacking freely.
    const offenceScale = 1 + (pr.stats.weaponPower * pr.stats.fireRate) / (50 * 2);
    return (pr.k("invulnerableBase") + pr.k("invulnerablePerSecond") * secs) * armourFactor(pr) * Math.min(2.5, offenceScale * 0.5 + 0.5);
  },
};
