// Life drain (def.lifesteal): heals the unit for a share of post-mitigation Integrity damage it deals from the
// chosen damage sources (basic attacks, Programs, Daemons, damage over time). Works as an always-on standing
// passive, a toggle, or a timed buff.
import { controllable, liveUnit } from "../api.ts";
import { addStatus } from "../status.ts";
import type { BlockSpec } from "../types.ts";
import { appliedSeconds, armourFactor, holdTicks, seconds } from "./common.ts";

const LIFESTEAL_SOURCES = ["basicAttack", "program", "daemon", "dot"];

export const defLifesteal: BlockSpec = {
  id: "def.lifesteal",
  axis: "def",
  tier: 2,
  category: "effect",
  status: "done",
  helpful: true,
  sustainable: true,
  summary: "Restores Integrity equal to a share of post-mitigation damage the unit deals from the named sources.",
  note: "Applies to Integrity damage dealt to Operatives, Drones and neutrals (not structures). Multiple lifesteal effects add up, capped at 80%. May stand in act.passive standing, act.toggle while, or as a timed buff.",
  params: {
    pct: { kind: "number", min: 0.02, max: 0.5, def: 0.1, unit: "share", doc: "Share of dealt damage restored as Integrity (0.1 = 10%)." },
    sources: { kind: "set", values: LIFESTEAL_SOURCES, def: ["basicAttack"], doc: "Damage sources that restore Integrity." },
    seconds: seconds(0.5, 60, "Duration when applied outside a standing passive or toggle.", 5),
  },
  slots: {},
  resolve(rt, n, c, x) {
    const t = liveUnit(rt, c.targetId);
    if (!t || !controllable(t)) return;
    const src = (n.p.sources as string[]).join(",");
    addStatus(rt, x, n, t, "lifesteal", { value: n.p.pct as number, stat: src, ticks: holdTicks(rt, c, n.p.seconds as number) });
  },
  value(pr, n, env) {
    const pct = n.p.pct as number;
    const sources = n.p.sources as string[];
    const secs = n.p.seconds as number;
    // Standing passives and toggles are up across the match; timed buffs count for the share of a minute they cover.
    const uptime = pr.holding
      ? 1
      : pr.sustained
        ? Math.min(1, secs / 60)
        : Math.min(1, (appliedSeconds(pr, secs, env) * pr.uses) / 60);
    // Program, Daemon and DoT lifesteal is priced across the build once every Program's damage is known (price.ts).
    if (sources.some((s) => s !== "basicAttack")) {
      pr.lifesteal(n, pct, sources, uptime * (pr.holding ? env.w : Math.min(1, env.w)));
    }
    if (sources.indexOf("basicAttack") < 0) return 0;
    const base = pr.rules.mitigationBase;
    const critMul = 1 + (Math.min(100, Math.max(0, pr.stats.critChance)) / 100) * Math.max(0, pr.rules.critMultiplier - 1);
    const kPen = Math.min(0.6, Math.max(0, pr.stats.kineticPen / 100));
    const perMinute = pr.stats.weaponPower * pr.stats.fireRate * critMul * 60;
    const opDmg = (perMinute * pr.k("attackOnOperatives") * base) / (base + pr.k("refTargetPlating") * (1 - kPen));
    const droneDmg = perMinute * pr.k("attackOnDrones") * pr.rules.lifesteal.droneFactor * pr.k("lifestealDroneShare");
    const healPerMinute = pct * (opDmg + droneDmg) * pr.k("healValue") * pr.k("lifestealCombatFactor") * armourFactor(pr);
    if (pr.sustained) return healPerMinute * uptime;
    // Inside a cast or trigger, value() returns value per use (multiplied by pr.g in price.ts).
    const perUse = Math.max(1e-9, pr.g);
    return (healPerMinute * uptime) / perUse;
  },
};
