// Damage reduction (def.damage_reduction): reduces incoming Kinetic and Tech damage by a percentage and/or flat amount.
import { controllable, liveUnit } from "../api.ts";
import { addStatus } from "../status.ts";
import type { BlockSpec } from "../types.ts";
import { armourFactor, buffUptime, holdTicks, seconds } from "./common.ts";

export const defDamageReduction: BlockSpec = {
  id: "def.damage_reduction",
  axis: "def",
  tier: 2,
  category: "effect",
  status: "done",
  helpful: true,
  sustainable: false,
  summary: "Reduces incoming Kinetic and Tech damage by a share and/or a flat amount per hit for a duration.",
  note: "Applied after Plating and Firewall and before shields; multiple percentage reductions take the strongest, flat reductions add up. Timed window only, bounded by the runtime damage-reduction uptime ceiling (45% of any 12 s window). Counterplay: Override (true) damage bypasses damage reduction completely; wait out the duration or switch targets.",
  params: {
    pct: { kind: "number", min: 0, max: 0.75, def: 0.3, unit: "share", doc: "Share of incoming Kinetic and Tech damage removed (0.3 = 30 % less)." },
    flat: { kind: "number", min: 0, max: 150, def: 0, unit: "damage", doc: "Flat Kinetic and Tech damage shaved off each hit." },
    seconds: seconds(0.5, 15, "Duration.", 3),
  },
  slots: {},
  check(n, _nodes, err) {
    if ((n.p.pct as number) <= 0 && (n.p.flat as number) <= 0) err('give a positive "pct" or "flat" reduction');
  },
  resolve(rt, n, c, x) {
    const t = liveUnit(rt, c.targetId);
    if (!t || !controllable(t)) return;
    const ticks = holdTicks(rt, c, n.p.seconds as number);
    const pct = n.p.pct as number;
    const flat = n.p.flat as number;
    if (pct > 0) {
      addStatus(rt, x, n, t, "damage_reduction", { value: pct, stat: "pct", ticks, key: `${x.seat}:${x.prog.id}:${n.idx}:dmgred_pct` });
    }
    if (flat > 0) {
      addStatus(rt, x, n, t, "damage_reduction", { value: flat, stat: "flat", ticks, key: `${x.seat}:${x.prog.id}:${n.idx}:dmgred_flat` });
    }
  },
  value(pr, n, env) {
    const pct = n.p.pct as number;
    const flat = n.p.flat as number;
    const secs = n.p.seconds as number;
    // Two-point hit spectrum (typical 65-dmg attacks/pokes + 450-dmg heavy spells) with the 15% damage floor:
    // strictly monotonic in both pct and flat while pricing combined flat+pct EHP gain accurately.
    const passSmall = Math.max(0.15, Math.max(0, 1 - flat / 65) * (1 - pct));
    const passHeavy = Math.max(0.15, Math.max(0, 1 - flat / 450) * (1 - pct));
    const effPass = 0.6 * passSmall + 0.4 * passHeavy;
    const ehpGain = (1 / effPass - 1) * pr.stats.integrity * armourFactor(pr) * pr.k("ehpUsesPerMinute");
    const hitsPerMin = pr.k("incomingAttacksPerMinute") + pr.k("incomingProgramsPerMinute") + pr.k("incomingWaveHitsPerMinute") * 0.4;
    const flatPerMin = flat * hitsPerMin * pr.k("dmgReductionFlatFactor") * 0.5;
    const totalPerMin = (ehpGain + flatPerMin) * pr.k("dmgReductionShare");
    if (pr.holding) return totalPerMin;
    const up = buffUptime(pr, secs, env);
    const perUse = pr.sustained ? 1 : Math.max(1e-9, pr.g);
    const effW = Math.max(1e-9, env.w > 0 ? env.w : env.fire);
    return (totalPerMin * up * Math.max(1, effW) * env.units) / (perUse * effW);
  },
};
