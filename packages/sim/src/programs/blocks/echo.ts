// Delayed damage echo (dmg.echo): marks a target for a duration, records post-mitigation Integrity damage it takes,
// and detonates for flat damage plus a share of the recorded total when the mark ends.
// Counterplay: shields, invulnerability, stasis and damage reduction deny recorded buildup during the mark;
// `def.cleanse` with scope `all` strips the mark before detonation; stasis or shields at expiry absorb the burst.
import type { DamageType } from "../../content/data.ts";
import { controllable, dealDamage, liveUnit, ticksOf } from "../api.ts";
import { addStatus } from "../status.ts";
import type { BlockSpec } from "../types.ts";
import { arrives, seconds } from "./common.ts";

export const dmgEcho: BlockSpec = {
  id: "dmg.echo",
  axis: "dmg",
  tier: 2,
  category: "effect",
  status: "done",
  hostile: true,
  countsAsHit: true,
  summary: "Marks a unit, recording post-mitigation Integrity damage during the window and repeating a share plus flat damage when it ends.",
  note: "Counterplay: shields, stasis and invulnerability prevent buildup during the mark; `def.cleanse` (scope `all`) strips the mark early; reactive defences absorb the expiry burst. Echo bursts never feed another echo mark.",
  params: {
    seconds: seconds(1, 8, "Window during which damage is recorded before detonation.", 3),
    pct: { kind: "number", min: 0.1, max: 0.6, def: 0.25, unit: "share", doc: "Share of recorded Integrity damage repeated on detonation." },
    flat: { kind: "number", min: 0, max: 300, def: 20, unit: "damage", doc: "Flat detonation damage added regardless of recorded damage." },
    type: { kind: "enum", values: ["tech", "kinetic", "override"], def: "tech", doc: "Damage type of the detonation." },
    from: { kind: "enum", values: ["owner", "team"], def: "owner", doc: "Whose damage to the marked target is recorded: only the caster or the whole team." },
  },
  slots: {},
  resolve(rt, n, c, x) {
    const t = liveUnit(rt, c.targetId);
    if (!t || !controllable(t)) return;
    const d = ticksOf(rt, n.p.seconds as number);
    // One echo mark per caster per target at a time: re-marking refreshes rather than multiplying echo stacks.
    addStatus(rt, x, n, t, "echo", { value: 0, stat: n.p.from as string, ticks: d, interval: d, key: `${x.seat}:echo`, c });
  },
  pulse(rt, n, s, t) {
    const total = ((n.p.flat as number) + s.value * (n.p.pct as number)) * s.mul;
    dealDamage(rt, s.exec, n, t, total, n.p.type as DamageType, false, true);
  },
  value(pr, n, env) {
    const secs = n.p.seconds as number;
    const pct = n.p.pct as number;
    const flat = n.p.flat as number;
    const from = n.p.from as string;
    const window = Math.min(secs, pr.k("fightSeconds"));
    const arr = arrives(pr, n.p.type as string);
    pr.echo(n, pct * pr.mul, window, arr, env);
    // Synergy with the build's own weapon output plus reference spell burst during the mark window.
    const ownDps = pr.stats.weaponPower * pr.stats.fireRate * pr.k("echoOwnerShare") + pr.k("echoRefDps");
    const teamExtra = from === "team" ? pr.k("echoTeamBonus") * pr.k("echoRefDps") : 0;
    const recorded = (ownDps + teamExtra) * window;
    // Delayed burst loses a small share to reactive counterplay (cleanse/stasis/shields).
    const raw = (flat + recorded * pct) * pr.mul * pr.k("echoDelayFactor");
    return raw * arr;
  },
};
