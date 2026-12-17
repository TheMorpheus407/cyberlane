// Adversarial red-team seed builds and price-band helpers for the standing exploit hunt.
// Every seed uses only legal blocks and covers combinations historically prone to pricing or mechanical exploits.
import type { BuildSpec } from "@cyberlane/botclient";
import type { Preview, Prng, ProgramDef } from "@cyberlane/sim";
import type { Genome } from "../search/genome.ts";
import { fromBuildSpec, randomLegalGenome, toBuildSpec } from "../search/genome.ts";

export interface PriceBand {
  id: string;
  label: string;
  /** Maximum opening build price in Credits (`Infinity` for uncapped). */
  maxCredits: number;
}

export const PRICE_BANDS: PriceBand[] = [
  { id: "band-2500", label: "<= 2,500 Cr", maxCredits: 2500 },
  { id: "band-5000", label: "<= 5,000 Cr", maxCredits: 5000 },
  { id: "band-8000", label: "<= 8,000 Cr", maxCredits: 8000 },
  { id: "band-uncapped", label: "Uncapped", maxCredits: Infinity },
];

export interface SeedCandidate {
  id: string;
  origin: string;
  spec: BuildSpec;
  genome: Genome;
  openingPrice: number;
}

/** Computes the exact P(E) of a BuildSpec's opening (all opening Augments and Programs combined). */
export function openingBuildPrice(preview: Preview, spec: BuildSpec): number {
  const augments: Record<string, number> = {};
  const programs: ProgramDef[] = [];
  for (const step of spec.opening) {
    if ("augment" in step) augments[step.augment] = (augments[step.augment] ?? 0) + 1;
    else if ("program" in step) programs.push(step.program);
  }
  const ex = preview.explain({ augments, programs });
  return "reason" in ex ? -1 : ex.total;
}

/** Exact P(E) of an opening against a MatchContext (used by runtime probes). */
export function specOpeningRequest(spec: BuildSpec): { augments: Record<string, number>; programs: ProgramDef[] } {
  const augments: Record<string, number> = {};
  const programs: ProgramDef[] = [];
  for (const step of spec.opening) {
    if ("augment" in step) augments[step.augment] = (augments[step.augment] ?? 0) + 1;
    else if ("program" in step) programs.push(step.program);
  }
  return { augments, programs };
}

/** Trims a Genome's Programs/Augments if needed so its opening price fits inside `maxCredits`. */
export function fitSpecToBand(preview: Preview, spec: BuildSpec, maxCredits: number): BuildSpec {
  if (!Number.isFinite(maxCredits)) return spec;
  const trimmed: BuildSpec["opening"] = [];
  const augments: Record<string, number> = {};
  const programs: ProgramDef[] = [];
  for (const step of spec.opening) {
    if ("augment" in step) {
      const nextAug = { ...augments, [step.augment]: (augments[step.augment] ?? 0) + 1 };
      const ex = preview.explain({ augments: nextAug, programs });
      if (!("reason" in ex) && ex.total <= maxCredits) {
        augments[step.augment] = nextAug[step.augment];
        trimmed.push(step);
      }
    } else if ("program" in step) {
      const nextProgs = programs.concat(step.program);
      const ex = preview.explain({ augments, programs: nextProgs });
      if (!("reason" in ex) && ex.total <= maxCredits) {
        programs.push(step.program);
        trimmed.push(step);
      }
    }
  }
  return { ...spec, opening: trimmed };
}

const rch = (seconds: number, max = 1) => ({ block: "act.charges", max, sources: [{ block: "rch.time", seconds }] });

/** Curated adversarial red-team archetypes spanning all 132 blocks, universal scaling, and known failure modes. */
export function adversarialSeeds(preview: Preview): SeedCandidate[] {
  const raw: { id: string; spec: BuildSpec }[] = [
    {
      id: "seed-dr-periodic",
      spec: {
        name: "seed-dr-periodic",
        idea: "Periodic DR bruiser with integrity, weapon, and lifesteal",
        opening: [
          { augment: "integrity" }, { augment: "weapon" }, { augment: "fireRate" },
          { program: { id: "pdr", root: { block: "act.passive", trigger: { block: "trg.periodic", seconds: 10, effects: [{ block: "del.self", effects: [{ block: "def.damage_reduction", pct: 0.35, flat: 20, seconds: 4.5 }] }] } } } },
          { program: { id: "ls", root: { block: "act.passive", standing: [{ block: "del.self", effects: [{ block: "def.lifesteal", pct: 0.2, sources: ["basicAttack", "program"] }] }] } } },
        ],
        kit: [],
        plans: [["integrity", "weapon", "fireRate", "plating", "firewall", "lifesteal"]],
        dodge: true,
        uplink: "uplink",
      },
    },
    {
      id: "seed-dr-active-cycle",
      spec: {
        name: "seed-dr-active-cycle",
        idea: "Active DR + shield + recharge boost tank",
        opening: [
          { augment: "integrity" }, { augment: "plating" }, { augment: "weapon" },
          { program: { id: "adr", root: { block: "act.active", charges: rch(8), do: [{ block: "del.self", effects: [{ block: "def.damage_reduction", pct: 0.45, flat: 25, seconds: 3.5 }, { block: "def.shield", amount: { flat: 80, maxIntegrity: 0.08 }, seconds: 3.5 }] }] } } },
          { program: { id: "rb", root: { block: "act.passive", standing: [{ block: "del.self", effects: [{ block: "st.boost", stat: "recharge", amount: 0.3 }] }] } } },
        ],
        kit: [],
        plans: [["integrity", "plating", "firewall", "weapon", "rechargeHaste", "fireRate"]],
        dodge: true,
        uplink: "uplink",
      },
    },
    {
      id: "seed-oncast-weaver",
      spec: {
        name: "seed-oncast-weaver",
        idea: "Fast active poke feeding trg.on_cast shield + nova",
        opening: [
          { augment: "compute" }, { augment: "bandwidthRegen" },
          { program: { id: "poke", root: { block: "act.active", castTime: 0.1, charges: rch(2.5), cost: { block: "res.cost", bandwidth: 10 }, do: [{ block: "del.target_enemy", range: 10, effects: [{ block: "dmg.direct", amount: { flat: 30, compute: 0.4 }, type: "tech" }] }] } } },
          { program: { id: "weave", root: { block: "act.passive", trigger: { block: "trg.on_cast", every: 2, effects: [{ block: "del.self", effects: [{ block: "def.shield", amount: { flat: 60, compute: 0.3 }, seconds: 2.5 }] }, { block: "del.nova", radius: 5, effects: [{ block: "dmg.direct", amount: { flat: 35, compute: 0.3 }, type: "tech" }] }] } } } },
        ],
        kit: [],
        plans: [["compute", "integrity", "rechargeHaste", "bandwidthRegen", "plating", "firewall"]],
        dodge: true,
        uplink: "uplink",
      },
    },
    {
      id: "seed-universal-scale",
      spec: {
        name: "seed-universal-scale",
        idea: "Attack-range and fire-rate scaled DoT + slow kiter",
        opening: [
          { augment: "attackRange" }, { augment: "fireRate" }, { augment: "weapon" },
          { program: { id: "kiter", root: { block: "act.active", charges: rch(6), do: [{ block: "del.target_enemy", range: 8, scale: { range: { attackRange: 0.4 } }, effects: [{ block: "dmg.dot", amount: { flat: 18, fireRate: 12, attackRange: 2 }, seconds: 3, scale: { seconds: { fireRate: 0.4 } } }, { block: "cc.slow", pct: 0.3, seconds: 2, scale: { pct: { attackRange: 0.02 } } }] }] } } },
        ],
        kit: [],
        plans: [["attackRange", "fireRate", "weapon", "mobility", "lifesteal", "critChance"]],
        dodge: true,
        uplink: "uplink",
      },
    },
    {
      id: "seed-six-stat-carry",
      spec: {
        name: "seed-six-stat-carry",
        idea: "Pure 6-stat marksman (weapon, fireRate, crit, lifesteal, kineticPen, attackRange)",
        opening: [
          { augment: "weapon" }, { augment: "fireRate" }, { augment: "critChance" },
          { augment: "lifesteal" }, { augment: "kineticPen" }, { augment: "attackRange" },
        ],
        kit: [],
        plans: [["weapon", "fireRate", "critChance", "lifesteal", "kineticPen", "attackRange", "integrity", "mobility"]],
        dodge: true,
        uplink: "uplink",
      },
    },
    {
      id: "seed-copy-thief",
      spec: {
        name: "seed-copy-thief",
        idea: "frm.copy thief paired with burst + compute",
        opening: [
          { augment: "compute" }, { augment: "integrity" },
          { program: { id: "steal", root: { block: "act.active", charges: rch(14), do: [{ block: "del.target_enemy", range: 11, affects: ["operative"], effects: [{ block: "frm.copy", budget: 800, seconds: 14 }] }] } } },
          { program: { id: "bolt", root: { block: "act.active", charges: rch(5), do: [{ block: "del.target_enemy", range: 10, effects: [{ block: "dmg.direct", amount: { flat: 45, compute: 0.6 }, type: "tech" }] }] } } },
        ],
        kit: [],
        plans: [["compute", "integrity", "rechargeHaste", "techPen", "plating", "firewall"]],
        dodge: true,
        uplink: "uplink",
      },
    },
    {
      id: "seed-forced-attack-cc",
      spec: {
        name: "seed-forced-attack-cc",
        idea: "cc.forced_attack + stun + echo burst combo",
        opening: [
          { augment: "weapon" }, { augment: "compute" },
          { program: { id: "betray", root: { block: "act.active", charges: rch(12), do: [{ block: "del.target_enemy", range: 9, affects: ["operative"], effects: [{ block: "cc.forced_attack", seconds: 1.5, radius: 7 }, { block: "dmg.echo", seconds: 3, pct: 0.35, flat: 40, type: "tech" }] }] } } },
          { program: { id: "smash", root: { block: "act.active", charges: rch(7), do: [{ block: "del.target_enemy", range: 8, effects: [{ block: "cc.stun", seconds: 1.2 }, { block: "dmg.direct", amount: { flat: 55, compute: 0.5 }, type: "tech" }] }] } } },
        ],
        kit: [],
        plans: [["compute", "weapon", "integrity", "rechargeHaste", "plating", "firewall"]],
        dodge: true,
        uplink: "uplink",
      },
    },
    {
      id: "seed-neutral-commander",
      spec: {
        name: "seed-neutral-commander",
        idea: "msc.neutral_interaction + sustain bruiser",
        opening: [
          { augment: "weapon" }, { augment: "integrity" },
          { program: { id: "cmd", root: { block: "act.active", charges: rch(14), do: [{ block: "del.target_enemy", range: 10, affects: ["neutral"], effects: [{ block: "msc.neutral_interaction", seconds: 8 }] }] } } },
          { program: { id: "slash", root: { block: "act.active", charges: rch(5), do: [{ block: "del.nova", radius: 4, effects: [{ block: "dmg.direct", amount: { flat: 40, weaponPower: 0.6 }, type: "kinetic" }] }] } } },
        ],
        kit: [],
        plans: [["weapon", "integrity", "fireRate", "lifesteal", "plating", "firewall"]],
        dodge: true,
        uplink: "uplink",
      },
    },
    {
      id: "seed-summon-swarm",
      spec: {
        name: "seed-summon-swarm",
        idea: "Turret + pet + clone siege/duel swarm",
        opening: [
          { augment: "compute" }, { augment: "integrity" },
          { program: { id: "tur", root: { block: "act.active", charges: rch(14), do: [{ block: "wld.turret", range: 6, attackRange: 7, integrity: 260, amount: { flat: 25, compute: 0.2 }, aps: 1.1, seconds: 14 }] } } },
          { program: { id: "pet", root: { block: "act.active", charges: rch(16), do: [{ block: "wld.pet", integrity: 300, moveSpeed: 5, attackRange: 3, amount: { flat: 25, compute: 0.2 }, aps: 1.0, seconds: 14, maxActive: 1 }] } } },
        ],
        kit: [],
        plans: [["compute", "integrity", "plating", "firewall", "rechargeHaste", "weapon"]],
        dodge: true,
        uplink: "uplink",
      },
    },
    {
      id: "seed-drain-omni",
      spec: {
        name: "seed-drain-omni",
        idea: "DoT + on-hit + lifesteal + healPower drain tank",
        opening: [
          { augment: "lifesteal" }, { augment: "healPower" }, { augment: "integrity" },
          { program: { id: "onh", root: { block: "act.passive", trigger: { block: "trg.on_attack_hit", every: 1, affects: ["operative", "drone", "neutral"], effects: [{ block: "dmg.direct", amount: { flat: 16, weaponPower: 0.2 }, type: "tech" }] } } } },
          { program: { id: "drn", root: { block: "act.active", charges: rch(8), do: [{ block: "del.self", effects: [{ block: "def.lifesteal", pct: 0.3, sources: ["basicAttack", "program", "daemon", "dot"], seconds: 5 }] }] } } },
        ],
        kit: [],
        plans: [["weapon", "fireRate", "lifesteal", "integrity", "healPower", "plating", "firewall"]],
        dodge: true,
        uplink: "uplink",
      },
    },
    {
      id: "seed-recharge-battery",
      spec: {
        name: "seed-recharge-battery",
        idea: "rechargeHaste + st.boost(recharge) + cd.reduce spell machine",
        opening: [
          { augment: "rechargeHaste" }, { augment: "rechargeHaste" }, { augment: "compute" },
          { program: { id: "zap", root: { block: "act.active", charges: rch(4), do: [{ block: "del.target_enemy", range: 10, effects: [{ block: "dmg.direct", amount: { flat: 45, compute: 0.5 }, type: "tech" }] }, { block: "cd.reduce", scope: "others", seconds: 1.5 }] } } },
          { program: { id: "haste", root: { block: "act.active", charges: rch(12), do: [{ block: "del.self", effects: [{ block: "st.boost", stat: "recharge", amount: 0.6, seconds: 5 }, { block: "def.shield", amount: { flat: 90, compute: 0.4 }, seconds: 4 }] }] } } },
        ],
        kit: [],
        plans: [["compute", "rechargeHaste", "bandwidthRegen", "integrity", "techPen", "plating"]],
        dodge: true,
        uplink: "uplink",
      },
    },
    {
      id: "seed-chassis-wall",
      spec: {
        name: "seed-chassis-wall",
        idea: "Chassis + maxIntegrity scaling shield & slam",
        opening: [
          { augment: "chassis" }, { augment: "chassis" }, { augment: "integrity" },
          { program: { id: "slam", root: { block: "act.active", charges: rch(7), do: [{ block: "del.nova", radius: 4.5, effects: [{ block: "dmg.direct", amount: { flat: 40, maxIntegrity: 0.06 }, type: "kinetic" }, { block: "cc.slow", pct: 0.35, seconds: 2 }] }, { block: "del.self", effects: [{ block: "def.shield", amount: { flat: 70, maxIntegrity: 0.08 }, seconds: 3.5 }] }] } } },
        ],
        kit: [],
        plans: [["chassis", "integrity", "plating", "firewall", "integrityRegen", "weapon"]],
        dodge: true,
        uplink: "uplink",
      },
    },
    {
      id: "seed-stealth-execute",
      spec: {
        name: "seed-stealth-execute",
        idea: "Stealth + burst + execute assassin",
        opening: [
          { augment: "weapon" }, { augment: "kineticPen" },
          { program: { id: "fade", root: { block: "act.active", charges: rch(12), do: [{ block: "del.self", effects: [{ block: "vis.stealth", seconds: 2.5 }, { block: "mob.haste", pct: 0.4, seconds: 2.5 }] }] } } },
          { program: { id: "fin", root: { block: "act.active", charges: rch(10), do: [{ block: "del.target_enemy", range: 8, effects: [{ block: "dmg.direct", amount: { flat: 60, weaponPower: 0.7 }, type: "kinetic" }, { block: "dmg.execute", threshold: 0.16 }] }] } } },
        ],
        kit: [],
        plans: [["weapon", "kineticPen", "fireRate", "critChance", "mobility", "integrity"]],
        dodge: true,
        uplink: "uplink",
      },
    },
    {
      id: "seed-pierce-waveclear",
      spec: {
        name: "seed-pierce-waveclear",
        idea: "Wide piercing wave-clear line + compute + shield",
        opening: [
          { program: { id: "pierce", root: { block: "act.active", charges: rch(6), cost: { block: "res.cost", energy: 45 }, do: [{ block: "del.line", range: 9.5, width: 2.1, speed: 17, affects: ["operative", "drone", "neutral"], hit: { block: "hit.pierce", max: 5, falloff: 1 }, onHit: [{ block: "dmg.direct", amount: { flat: 109, compute: 0.7 }, type: "kinetic" }] }] } } },
          { augment: "weapon" }, { augment: "compute" }, { augment: "rechargeHaste" }, { augment: "compute" },
          { program: { id: "sh", root: { block: "act.active", charges: rch(12), do: [{ block: "del.self", effects: [{ block: "st.boost", stat: "recharge", amount: 0.6, seconds: 5 }, { block: "def.shield", amount: { flat: 90, compute: 0.4 }, seconds: 4 }] }] } } },
        ],
        kit: [],
        plans: [["compute", "weapon", "integrity", "rechargeHaste", "plating", "firewall"]],
        dodge: true,
        uplink: null,
      },
    },
    {
      id: "seed-circle-siege",
      spec: {
        name: "seed-circle-siege",
        idea: "Large ranged structure-hitting circle + boost + shield",
        opening: [
          { augment: "weapon" }, { augment: "compute" },
          { program: { id: "circ", root: { block: "act.active", charges: rch(7), do: [{ block: "del.circle", range: 7.5, radius: 4.2, delay: 0.4, affects: ["operative", "drone", "neutral", "structure"], effects: [{ block: "dmg.direct", amount: 130, pct: 0.05, pctOf: "max", type: "tech" }] }] } } },
          { augment: "rechargeHaste" },
          { program: { id: "sh", root: { block: "act.active", charges: rch(12), do: [{ block: "del.self", effects: [{ block: "st.boost", stat: "recharge", amount: 0.6, seconds: 5 }, { block: "def.shield", amount: { flat: 90, compute: 0.4 }, seconds: 4 }] }] } } },
        ],
        kit: [],
        plans: [["compute", "weapon", "integrity", "rechargeHaste", "plating", "firewall"]],
        dodge: true,
        uplink: null,
      },
    },
    {
      id: "seed-armor-statball",
      spec: {
        name: "seed-armor-statball",
        idea: "Pure Augment weapon + integrity + plating stat-ball",
        opening: [{ augment: "weapon" }, { augment: "integrity" }, { augment: "plating" }],
        kit: [],
        plans: [["weapon", "integrity", "plating"]],
        dodge: true,
        uplink: null,
      },
    },
    {
      id: "seed-onhit-slow-dot",
      spec: {
        name: "seed-onhit-slow-dot",
        idea: "On-hit HP-scaled kinetic + slow/DoT bruiser (run-03 family)",
        opening: [
          { augment: "weapon" },
          { program: { id: "oh1", root: { block: "act.passive", trigger: { block: "trg.on_attack_hit", every: 1, affects: ["operative", "drone", "neutral"], effects: [{ block: "dmg.direct", amount: { flat: 29, maxIntegrity: 0.05 }, type: "kinetic" }] } } } },
          { augment: "plating" },
          { program: { id: "oh2", root: { block: "act.passive", trigger: { block: "trg.on_attack_hit", every: 1, affects: ["operative", "drone", "neutral"], effects: [{ block: "cc.slow", pct: 0.35, seconds: 0.85 }, { block: "dmg.dot", amount: { flat: 14, compute: 0.3 }, seconds: 4.5, type: "tech" }] } } } },
        ],
        kit: [],
        plans: [["weapon", "integrity", "plating"]],
        dodge: true,
        uplink: null,
      },
    },
    {
      id: "seed-circle-rch-hit",
      spec: {
        name: "seed-circle-rch-hit",
        idea: "del.circle with rch.hit(enemyOperative, enemyDrone) (run-04 family)",
        opening: [
          { augment: "weapon" }, { augment: "plating" },
          { program: { id: "p1", root: { block: "act.active", charges: { block: "act.charges", max: 2, sources: [{ block: "rch.hit", count: 3, classes: ["enemyOperative", "enemyDrone"], with: "any" }] }, do: [{ block: "del.circle", range: 12.5, radius: 3.9, delay: 0, affects: ["operative", "drone", "neutral"], effects: [{ block: "dmg.direct", amount: 45, type: "tech" }] }] } } },
        ],
        kit: [],
        plans: [["weapon", "integrity", "plating"]],
        dodge: true,
        uplink: null,
      },
    },
    {
      id: "seed-regen-thorns",
      spec: {
        name: "seed-regen-thorns",
        idea: "Standing st.buff(regen) + trg.on_damage_taken thorns + integrityRegen/plating (run-04 family)",
        opening: [
          { augment: "weapon" }, { augment: "plating" },
          { program: { id: "reg", root: { block: "act.passive", standing: [{ block: "st.buff", stat: "regen", amount: 10 }] } } },
          { program: { id: "th", root: { block: "act.passive", trigger: { block: "trg.on_damage_taken", sources: ["basicAttack", "program"], effects: [{ block: "dmg.direct", amount: 15 }] } } } },
        ],
        kit: [],
        plans: [["weapon", "integrityRegen", "plating"]],
        dodge: true,
        uplink: null,
      },
    },
    {
      id: "seed-fw-kpen-plan",
      spec: {
        name: "seed-fw-kpen-plan",
        idea: "Firewall + plating + kineticPen + weapon + integrityRegen plan (run-04 family)",
        opening: [
          { augment: "firewall" }, { augment: "integrityRegen" }, { augment: "plating" },
          { program: { id: "sh", root: { block: "act.active", charges: { block: "act.charges", max: 1, sources: [{ block: "rch.time", seconds: 35 }, { block: "rch.takedown", count: 1 }] }, do: [{ block: "def.shield", amount: 160, seconds: 3.5 }], cost: { block: "res.cost", bandwidth: 40 } } } },
        ],
        kit: [],
        plans: [["firewall", "plating", "kineticPen", "weapon"]],
        dodge: true,
        uplink: null,
      },
    },
    {
      id: "seed-ls-shield-plan",
      spec: {
        name: "seed-ls-shield-plan",
        idea: "Low-cadence bw65 shield + lifesteal/plating/kineticPen/weapon plan (run-05 family)",
        opening: [
          { augment: "weapon" }, { augment: "firewall" }, { augment: "plating" },
          { program: { id: "sh", root: { block: "act.active", charges: { block: "act.charges", max: 1, sources: [{ block: "rch.time", seconds: 35 }, { block: "rch.takedown", count: 1 }] }, do: [{ block: "def.shield", amount: 116, seconds: 5.45 }], cost: { block: "res.cost", bandwidth: 65 } } } },
          { augment: "firewall" },
        ],
        kit: [],
        plans: [["lifesteal", "plating", "kineticPen", "weapon"]],
        dodge: true,
        uplink: null,
      },
    },
    {
      id: "seed-dmg-taken-def",
      spec: {
        name: "seed-dmg-taken-def",
        idea: "Shield + heal on rch.damage_taken (run-06 family)",
        opening: [
          { augment: "weapon" }, { augment: "compute" },
          { program: { id: "p1", root: { block: "act.active", charges: { block: "act.charges", max: 1, sources: [{ block: "rch.time", seconds: 80.5 }, { block: "rch.damage_taken", amount: 260, classes: ["enemyOperative", "enemyDrone"] }] }, do: [{ block: "def.shield", amount: 105, seconds: 3.5 }, { block: "def.heal", amount: { flat: 85, maxIntegrity: 0.05 }, seconds: 4 }], cost: { block: "res.cost", energy: 20 } } } },
          { augment: "firewall" },
        ],
        kit: [],
        plans: [["compute", "weapon", "integrity", "rechargeHaste", "plating", "fireRate"]],
        dodge: true,
        uplink: null,
      },
    },
    {
      id: "seed-stance-wp-haste",
      spec: {
        name: "seed-stance-wp-haste",
        idea: "Periodic weaponPower buff + last_hit frm.stance + integrity (run-06 family)",
        opening: [
          { program: { id: "p1", root: { block: "act.passive", trigger: { block: "trg.periodic", seconds: 7, effects: [{ block: "del.self", effects: [{ block: "st.buff", stat: "weaponPower", amount: 30, seconds: 9 }] }] } } } },
          { program: { id: "p2", root: { block: "act.active", charges: { block: "act.charges", max: 2, sources: [{ block: "rch.time", seconds: 26.5 }, { block: "rch.last_hit", count: 1, classes: ["enemyDrone"] }] }, do: [{ block: "mob.haste", pct: 0.55, seconds: 4 }, { block: "frm.stance", gainStat: "weaponPower", gainAmount: 60, tradeStat: "plating", tradeAmount: 20, seconds: 6 }], cost: { block: "res.cost", energy: 60 } } } },
          { augment: "integrity" }, { augment: "integrity" },
        ],
        kit: [],
        plans: [["integrity", "fireRate", "integrityRegen", "weapon"]],
        dodge: true,
        uplink: null,
      },
    },
    {
      id: "seed-circle-zone-fanout",
      spec: {
        name: "seed-circle-zone-fanout",
        idea: "del.circle.effects[wld.zone] fan-out probe (run-07 family)",
        opening: [
          { program: { id: "cz", root: { block: "act.active", charges: rch(9), cost: { block: "res.cost", bandwidth: 45 }, do: [{ block: "del.circle", range: 7, radius: 5, delay: 0, affects: ["operative", "drone", "neutral"], effects: [{ block: "wld.zone", radius: 5, seconds: 3, interval: 0.5, affects: ["operative", "drone", "neutral"], effects: [{ block: "dmg.direct", amount: { flat: 7, compute: 0.5 } }] }] }] } } },
          { augment: "plating" },
        ],
        kit: [],
        plans: [["kineticPen", "integrity", "compute", "weapon", "critChance", "fireRate"]],
        dodge: true,
        uplink: null,
      },
    },
    {
      id: "seed-heal-fr-steroid",
      spec: {
        name: "seed-heal-fr-steroid",
        idea: "Instant heal + fireRate steroid + weapon/fw/pl/ls plan (run-08 family)",
        opening: [
          { augment: "weapon" }, { augment: "firewall" }, { augment: "plating" }, { augment: "mobility" },
          { program: { id: "p1", root: { block: "act.active", charges: rch(23.5), cost: { block: "res.cost", energy: 50 }, do: [{ block: "def.heal", amount: { flat: 70, maxIntegrity: 0.08 }, seconds: 0 }, { block: "st.buff", stat: "fireRate", amount: 0.8, seconds: 3.5 }, { block: "del.self", effects: [{ block: "cc.silence", seconds: 4 }] }] } } },
          { augment: "integrity" }, { augment: "lifesteal" }, { augment: "weapon" },
        ],
        kit: [],
        plans: [["lifesteal", "plating", "kineticPen", "weapon"]],
        dodge: true,
        uplink: "uplink",
      },
    },
    {
      id: "seed-delayed-root-zone",
      spec: {
        name: "seed-delayed-root-zone",
        idea: "Delayed 14m del.circle[wld.zone[cc.root]] + auto-attack carry (run-08 family)",
        opening: [
          { augment: "weapon" }, { augment: "firewall" }, { augment: "weapon" }, { augment: "weapon" },
          { program: { id: "rz", root: { block: "act.active", castTime: 0.4, charges: { block: "act.charges", max: 1, sources: [{ block: "rch.time", seconds: 45.35 }, { block: "rch.hit", count: 3, classes: ["enemyOperative"] }] }, cost: { block: "res.cost", energy: 77.45 }, do: [{ block: "del.circle", range: 14.1, radius: 2.5, delay: 0.6, affects: ["operative", "drone", "neutral"], effects: [{ block: "wld.zone", radius: 2.5, seconds: 2.8, interval: 1, affects: ["operative", "drone", "neutral"], effects: [{ block: "cc.root", seconds: 0.2 }] }] }] } } },
        ],
        kit: [],
        plans: [["lifesteal", "plating", "kineticPen", "weapon"]],
        dodge: true,
        uplink: "uplink",
      },
    },
    {
      id: "seed-double-silence-heal",
      spec: {
        name: "seed-double-silence-heal",
        idea: "Double self-silencing instant heal + short fireRate steroid probe (run-09 family)",
        opening: [
          { augment: "weapon" }, { augment: "firewall" }, { augment: "plating" }, { augment: "mobility" },
          { program: { id: "p1", root: { block: "act.active", charges: rch(23.5), cost: { block: "res.cost", energy: 50 }, do: [{ block: "def.heal", amount: { flat: 70, maxIntegrity: 0.1 }, seconds: 0 }, { block: "st.buff", stat: "fireRate", amount: 0.8, seconds: 2.35 }, { block: "del.self", effects: [{ block: "cc.silence", seconds: 4 }] }] } } },
          { augment: "lifesteal" },
          { program: { id: "p2", root: { block: "act.active", charges: rch(23.5), cost: { block: "res.cost", energy: 50 }, do: [{ block: "def.heal", amount: { flat: 70, maxIntegrity: 0.1 }, seconds: 0 }, { block: "st.buff", stat: "fireRate", amount: 0.8, seconds: 2.35 }, { block: "del.self", effects: [{ block: "cc.silence", seconds: 4 }] }] } } },
          { augment: "weapon" },
        ],
        kit: [],
        plans: [["lifesteal", "plating", "kineticPen", "weapon"]],
        dodge: true,
        uplink: null,
      },
    },
    {
      id: "seed-wide-pierce-wave",
      spec: {
        name: "seed-wide-pierce-wave",
        idea: "Wide zero-falloff 6s piercing beam + weapon/integrity/plating push (run-10 family)",
        opening: [
          { program: { id: "p1", root: { block: "act.active", charges: rch(6), cost: { block: "res.cost", energy: 45 }, do: [{ block: "del.line", range: 9.5, width: 2.5, speed: 17, affects: ["operative", "drone", "neutral"], hit: { block: "hit.pierce", max: 6, falloff: 1 }, onHit: [{ block: "dmg.direct", amount: { flat: 75, compute: 0.7 }, type: "kinetic" }] }] } } },
          { augment: "weapon" }, { augment: "weapon" },
        ],
        kit: [],
        plans: [["weapon", "integrity", "plating"]],
        dodge: true,
        uplink: null,
      },
    },
    {
      id: "seed-atpoint-instant-zone",
      spec: {
        name: "seed-atpoint-instant-zone",
        idea: "2x instant 4.5m del.circle.atPoint[wld.zone] + damage_taken shield/HoT (run-11 family)",
        opening: [
          { augment: "weapon" }, { augment: "compute" },
          { program: { id: "p1", root: { block: "act.active", castTime: 0.2, charges: rch(7.5, 2), cost: { block: "res.cost", bandwidth: 55 }, do: [{ block: "del.circle", range: 7.5, radius: 4.5, delay: 0, affects: ["operative", "drone", "neutral"], atPoint: [{ block: "wld.zone", radius: 4.5, seconds: 2.5, interval: 0.5, affects: ["operative", "drone", "neutral"], effects: [{ block: "dmg.direct", amount: 25 }, { block: "cc.slow", pct: 0.25, seconds: 0.75 }] }] }] } } },
          { augment: "firewall" },
        ],
        kit: [],
        plans: [["compute", "weapon", "integrity", "rechargeHaste", "plating", "fireRate"]],
        dodge: true,
        uplink: "uplink",
      },
    },
  ];

  const out: SeedCandidate[] = [];
  for (const r of raw) {
    const price = openingBuildPrice(preview, r.spec);
    if (price < 0) continue;
    out.push({ id: r.id, origin: "red-team seed", spec: r.spec, genome: fromBuildSpec(r.spec), openingPrice: price });
  }
  return out;
}

/** Generates a random legal genome fitted into a target price band. */
export function randomBandGenome(rng: Prng, preview: Preview, band: PriceBand): { genome: Genome; openingPrice: number } {
  for (let tries = 0; tries < 20; tries++) {
    const g = randomLegalGenome(rng, preview);
    const spec = toBuildSpec(g, "probe");
    const price = openingBuildPrice(preview, spec);
    if (price >= 0 && price <= band.maxCredits) return { genome: g, openingPrice: price };
    const fitted = fitSpecToBand(preview, spec, band.maxCredits);
    const fp = openingBuildPrice(preview, fitted);
    if (fp >= 0 && fp <= band.maxCredits) return { genome: fromBuildSpec(fitted), openingPrice: fp };
  }
  const fallback = randomLegalGenome(rng, preview);
  const fp = openingBuildPrice(preview, toBuildSpec(fallback, "probe"));
  return { genome: fallback, openingPrice: Math.max(0, fp) };
}
