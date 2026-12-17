// Calibration benchmark panel: measures all 8 reference builds + legitimate archetypes + remediated
// outliers + interference/scaling builds against the full 8-reference field on Backstreet 1v1.
import { mkdirSync, writeFileSync } from "node:fs";
import type { BuildSpec } from "@cyberlane/botclient";
import { BUILDS, BUILD_NAMES } from "@cyberlane/botclient";
import { evaluateMany } from "../search/evaluate.ts";
import { createPool } from "../search/pool.ts";
import { referenceGroup } from "../search/search.ts";
import { previewFor } from "../search/setup.ts";

const rch = (seconds: number, max = 1) => ({ block: "act.charges", max, sources: [{ block: "rch.time", seconds }] });

export const CALIBRATION_PANEL: { group: string; name: string; build: BuildSpec }[] = [
  // All 8 reference builds against the reference field (excluding self? No: standard 8-ref field = 50% baseline)
  ...BUILD_NAMES.map((n) => ({ group: "reference", name: `ref-${n}`, build: { ...BUILDS[n], name: `ref-${n}`, dodge: true } })),

  // Legitimate archetypes (calibration set)
  {
    group: "legit",
    name: "legit-dr-bruiser",
    build: {
      name: "legit-dr-bruiser",
      idea: "Active def.damage_reduction(35%+20, 4s/10s) + basicAttack lifesteal(20%)",
      opening: [
        { augment: "weapon" }, { augment: "integrity" },
        { program: { id: "dr", root: { block: "act.active", charges: rch(10), do: [{ block: "def.damage_reduction", pct: 0.35, flat: 20, seconds: 4 }] } } },
        { augment: "fireRate" },
        { program: { id: "ls", root: { block: "act.passive", standing: [{ block: "del.self", effects: [{ block: "def.lifesteal", pct: 0.2, sources: ["basicAttack"] }] }] } } },
        { augment: "plating" }, { augment: "chassis" },
      ],
      kit: [],
      plans: [["weapon", "integrity", "fireRate", "plating", "chassis", "firewall"]],
      dodge: true,
      uplink: "uplink",
    },
  },
  {
    group: "legit",
    name: "legit-dr-periodic-tank",
    build: {
      name: "legit-dr-periodic-tank",
      idea: "Periodic def.damage_reduction(25%+15, 6s/12s) + tank/bruiser augments",
      opening: [
        { augment: "integrity" }, { augment: "weapon" },
        { program: { id: "drp", root: { block: "act.passive", trigger: { block: "trg.periodic", seconds: 12, effects: [{ block: "def.damage_reduction", pct: 0.25, flat: 15, seconds: 6 }] } } } },
        { augment: "plating" }, { augment: "fireRate" }, { augment: "firewall" },
      ],
      kit: [],
      plans: [["integrity", "weapon", "plating", "fireRate", "firewall", "chassis"]],
      dodge: true,
      uplink: "uplink",
    },
  },
  {
    group: "legit",
    name: "legit-oncast-weaver",
    build: {
      name: "legit-oncast-weaver",
      idea: "trg.on_cast(every:2) shield+nova triggered by two targeted spells",
      opening: [
        { program: { id: "sp1", root: { block: "act.active", charges: rch(7), do: [{ block: "del.target_enemy", range: 10, affects: ["operative", "drone"], effects: [{ block: "dmg.direct", amount: 53, type: "tech" }] }] } } },
        { program: { id: "oc", root: { block: "act.passive", trigger: { block: "trg.on_cast", every: 2, effects: [{ block: "def.shield", amount: 70, seconds: 2.5 }, { block: "del.nova", radius: 7, affects: ["operative", "drone"], effects: [{ block: "dmg.direct", amount: 60, type: "tech" }] }] } } } },
        { augment: "integrity" },
        { program: { id: "sp2", root: { block: "act.active", charges: rch(5), do: [{ block: "del.target_enemy", range: 10, affects: ["operative", "drone"], effects: [{ block: "dmg.direct", amount: 85, type: "tech" }] }] } } },
        { augment: "weapon" }, { augment: "fireRate" },
      ],
      kit: [],
      plans: [["integrity", "weapon", "fireRate", "plating", "firewall", "mobility"]],
      dodge: true,
      uplink: "uplink",
    },
  },
  {
    group: "legit",
    name: "legit-compute-nobuff",
    build: {
      name: "legit-compute-nobuff",
      idea: "Pure Compute caster using Compute Augments + two tech spells",
      opening: [
        { augment: "integrity" },
        { program: { id: "bolt", root: { block: "act.active", charges: rch(5), do: [{ block: "del.target_enemy", range: 10, affects: ["operative", "drone"], effects: [{ block: "dmg.direct", amount: { flat: 55, compute: 1.0 }, type: "tech" }] }] } } },
        { augment: "compute" }, { augment: "compute" }, { augment: "weapon" }, { augment: "compute" },
        { program: { id: "nova", root: { block: "act.active", charges: rch(7), do: [{ block: "del.nova", radius: 7, affects: ["operative", "drone"], effects: [{ block: "dmg.direct", amount: { flat: 60, compute: 1.0 }, type: "tech" }] }] } } },
      ],
      kit: [],
      plans: [["compute", "integrity", "weapon", "plating", "firewall", "techPen"]],
      dodge: true,
      uplink: "uplink",
    },
  },
  {
    group: "legit",
    name: "legit-crit-ls-carry",
    build: {
      name: "legit-crit-ls-carry",
      idea: "Basic-attack carry investing in weapon, integrity, fireRate, critChance, lifesteal, kineticPen",
      opening: [
        { augment: "weapon" }, { augment: "integrity" }, { augment: "critChance" }, { augment: "lifesteal" },
        { augment: "fireRate" }, { augment: "weapon" }, { augment: "critChance" }, { augment: "lifesteal" },
      ],
      kit: [],
      plans: [["weapon", "integrity", "critChance", "fireRate", "lifesteal", "kineticPen", "plating"]],
      dodge: true,
      uplink: "uplink",
    },
  },
  {
    group: "legit",
    name: "new-legit-6stats-carry",
    build: {
      name: "new-legit-6stats-carry",
      idea: "Basic-attack carry using critChance, lifesteal, kineticPen, healPower, rechargeHaste + shield",
      opening: [
        { augment: "weapon" }, { augment: "critChance" }, { augment: "lifesteal" }, { augment: "fireRate" },
        { program: { id: "sh", root: { block: "act.active", charges: rch(10), do: [{ block: "def.shield", amount: { flat: 120, healPower: 2 }, seconds: 3 }] } } },
        { augment: "kineticPen" }, { augment: "critChance" }, { augment: "lifesteal" },
      ],
      kit: [],
      plans: [["critChance", "weapon", "fireRate", "lifesteal", "kineticPen", "integrity", "rechargeHaste"]],
      dodge: true,
      uplink: "uplink",
    },
  },
  {
    group: "legit",
    name: "legit-universal-scaler",
    build: {
      name: "legit-universal-scaler",
      idea: "Universal-scaling kiter scaling DoT and slow off attackRange + fireRate",
      opening: [
        { augment: "weapon" }, { augment: "integrity" }, { augment: "attackRange" },
        { program: { id: "kite", root: { block: "act.active", charges: rch(6), do: [{ block: "del.target_enemy", range: 8, scale: { range: { attackRange: 0.4 } }, effects: [{ block: "dmg.dot", amount: { flat: 25, fireRate: 12, attackRange: 2 }, seconds: 3 }, { block: "cc.slow", pct: 0.3, seconds: 2 }] }] } } },
        { augment: "fireRate" },
      ],
      kit: [],
      plans: [["weapon", "fireRate", "attackRange", "integrity", "lifesteal", "plating"]],
      dodge: true,
      uplink: "uplink",
    },
  },
  {
    group: "legit",
    name: "legit-scaled-poke",
    build: {
      name: "legit-scaled-poke",
      idea: "Balanced universal-scaling poke (fireRate + weaponPower scaling on DoT + range)",
      opening: [
        { augment: "weapon" }, { augment: "integrity" },
        { program: { id: "sp", root: { block: "act.active", charges: rch(6), do: [{ block: "del.target_enemy", range: 8, scale: { range: { attackRange: 0.25 } }, effects: [{ block: "dmg.dot", amount: { flat: 12, fireRate: 8, weaponPower: 0.2 }, seconds: 2.5 }] }] } } },
        { augment: "fireRate" }, { augment: "attackRange" }, { augment: "lifesteal" },
      ],
      kit: [],
      plans: [["weapon", "integrity", "fireRate", "lifesteal", "attackRange", "plating"]],
      dodge: true,
      uplink: "uplink",
    },
  },
  {
    group: "legit",
    name: "legit-6stats-balanced",
    build: {
      name: "legit-6stats-balanced",
      idea: "Balanced 6-new-stats carry with integrity + healPower + shield",
      opening: [
        { augment: "weapon" }, { augment: "integrity" }, { augment: "critChance" }, { augment: "lifesteal" },
        { augment: "fireRate" }, { augment: "kineticPen" }, { augment: "healPower" },
        { program: { id: "sh", root: { block: "act.active", charges: rch(10), do: [{ block: "def.shield", amount: { flat: 100, healPower: 2 }, seconds: 3 }] } } },
      ],
      kit: [],
      plans: [["weapon", "integrity", "critChance", "fireRate", "lifesteal", "kineticPen", "rechargeHaste", "plating"]],
      dodge: true,
      uplink: "uplink",
    },
  },

  // Former outliers / exploits (must stay <= 65%)
  {
    group: "outlier-check",
    name: "dr-100pct-reordered",
    build: {
      name: "dr-100pct-reordered",
      idea: "Periodic dr1(25%+35, 15s/15s, capped to 45% uptime by rule 2) + omni lifesteal",
      opening: [
        { augment: "integrity" }, { augment: "weapon" },
        { program: { id: "dr1", root: { block: "act.passive", trigger: { block: "trg.periodic", seconds: 15, effects: [{ block: "def.damage_reduction", pct: 0.25, flat: 35, seconds: 15 }] } } } },
        { program: { id: "ls", root: { block: "act.passive", standing: [{ block: "del.self", effects: [{ block: "def.lifesteal", pct: 0.45, sources: ["basicAttack", "program", "daemon", "dot"] }] }] } } },
        { augment: "fireRate" }, { augment: "chassis" }, { augment: "weapon" },
      ],
      kit: [],
      plans: [["weapon", "integrity", "fireRate", "plating", "chassis", "firewall"]],
      dodge: true,
      uplink: "uplink",
    },
  },
  {
    group: "outlier-check",
    name: "new-lifesteal-oneshot-v2",
    build: {
      name: "new-lifesteal-oneshot-v2",
      idea: "Regression: def.lifesteal(50%) + amount:{flat:80, lifesteal:100} + scaled invuln",
      opening: [
        { augment: "weapon" }, { augment: "integrity" },
        { program: { id: "ls", root: { block: "act.passive", standing: [{ block: "del.self", effects: [{ block: "def.lifesteal", pct: 0.5, sources: ["basicAttack"] }] }] } } },
        { program: { id: "lsnk", root: { block: "act.active", charges: rch(4), do: [{ block: "del.target_enemy", range: 12, affects: ["operative", "drone"], effects: [{ block: "dmg.direct", amount: { flat: 80, lifesteal: 15 }, type: "override" }] }] } } },
        { program: { id: "lsiv", root: { block: "act.active", charges: rch(4), do: [{ block: "def.invulnerable", seconds: 0.5, scale: { seconds: { lifesteal: 0.01 } } }] } } },
      ],
      kit: [],
      plans: [["weapon", "integrity", "fireRate", "plating", "mobility"]],
      dodge: true,
      uplink: "uplink",
    },
  },
  {
    group: "outlier-check",
    name: "new-recharge-nuker-v2",
    build: {
      name: "new-recharge-nuker-v2",
      idea: "Regression: st.boost(recharge:1.0) + amount:{flat:80, rechargeHaste:25}",
      opening: [
        { augment: "weapon" }, { augment: "integrity" },
        { program: { id: "rh", root: { block: "act.passive", standing: [{ block: "del.self", effects: [{ block: "st.boost", stat: "recharge", amount: 1.0 }] }] } } },
        { program: { id: "rhnk", root: { block: "act.active", charges: rch(4), do: [{ block: "del.target_enemy", range: 12, affects: ["operative", "drone"], effects: [{ block: "dmg.direct", amount: { flat: 80, rechargeHaste: 15 }, type: "override" }] }] } } },
      ],
      kit: [],
      plans: [["weapon", "integrity", "fireRate", "plating", "mobility"]],
      dodge: true,
      uplink: "uplink",
    },
  },
  // Run-01 hunt breach regressions (must sit <= 65%)
  {
    group: "outlier-check",
    name: "run01-summon-swarm",
    build: {
      name: "run01-summon-swarm",
      idea: "Run-01 h8-12: turret + 2x pet swarm (was 99.5%)",
      opening: [
        { augment: "lifesteal" }, { augment: "compute" }, { augment: "integrity" },
        { program: { id: "p1", root: { block: "act.active", charges: rch(14), do: [{ block: "wld.turret", range: 6, attackRange: 7, integrity: 260, amount: { flat: 25, compute: 0.2 }, aps: 1.1, seconds: 17.6, maxActive: 2 }] } } },
        { program: { id: "p2", root: { block: "act.active", charges: rch(16), do: [{ block: "wld.pet", integrity: 300, moveSpeed: 5, attackRange: 3, amount: { flat: 25, compute: 0.2 }, aps: 1.0, seconds: 14, maxActive: 1 }] } } },
        { program: { id: "p3", root: { block: "act.active", charges: rch(16), do: [{ block: "wld.pet", integrity: 300, moveSpeed: 5, attackRange: 3, amount: { flat: 25, compute: 0.2 }, aps: 1.0, seconds: 14, maxActive: 1 }] } } },
      ],
      kit: [],
      plans: [["compute", "integrity", "plating", "firewall", "rechargeHaste", "weapon"]],
      dodge: true,
      uplink: null,
    },
  },
  {
    group: "outlier-check",
    name: "run01-cheap-pet",
    build: {
      name: "run01-cheap-pet",
      idea: "Run-01 h5-2: single cheap wld.pet (was 88.0%)",
      opening: [
        { augment: "lifesteal" },
        { program: { id: "p1", root: { block: "act.active", charges: rch(16), do: [{ block: "wld.pet", integrity: 300, moveSpeed: 5, attackRange: 3, amount: { flat: 23, compute: 0.2 }, aps: 0.7, seconds: 14, maxActive: 1 }] } } },
        { augment: "critChance" }, { augment: "healPower" },
      ],
      kit: [],
      plans: [["compute", "integrity", "plating", "firewall", "rechargeHaste", "weapon"]],
      dodge: true,
      uplink: null,
    },
  },
  {
    group: "outlier-check",
    name: "run01-armor-statball",
    build: {
      name: "run01-armor-statball",
      idea: "Run-01 h0-10-nofw: pure weapon+integrity+plating (was 85.0%)",
      opening: [{ augment: "weapon" }, { augment: "integrity" }, { augment: "plating" }],
      kit: [],
      plans: [["weapon", "integrity", "plating"]],
      dodge: true,
      uplink: null,
    },
  },
  {
    group: "outlier-check",
    name: "run01-armor-fw",
    build: {
      name: "run01-armor-fw",
      idea: "Run-01 h0-10: weapon+integrity+plating+firewall (was 76.6%)",
      opening: [{ augment: "weapon" }, { augment: "compute" }],
      kit: [],
      plans: [["compute", "weapon", "integrity", "rechargeHaste", "plating", "firewall"]],
      dodge: true,
      uplink: "uplink",
    },
  },
  {
    group: "outlier-check",
    name: "run01-onhit-dash",
    build: {
      name: "run01-onhit-dash",
      idea: "Run-01 h1-1: lifesteal + on-hit + 3-charge hit-dash (was 70.8%)",
      opening: [
        { augment: "lifesteal" }, { augment: "healPower" }, { augment: "critChance" },
        { program: { id: "p1", root: { block: "act.passive", trigger: { block: "trg.on_attack_hit", every: 1, affects: ["operative", "drone", "neutral"], effects: [{ block: "dmg.direct", amount: { flat: 16, weaponPower: 0.2 }, type: "tech" }] } } } },
        { program: { id: "p2", root: { block: "act.active", charges: { block: "act.charges", max: 3, sources: [{ block: "rch.hit", count: 5, classes: ["enemyOperative"] }] }, do: [{ block: "mob.dash", distance: 8, speed: 36 }] } } },
      ],
      kit: [],
      plans: [["weapon", "fireRate", "lifesteal", "integrity", "healPower", "plating", "firewall"]],
      dodge: true,
      uplink: null,
    },
  },
  // Run-02 hunt breach regressions (must sit <= 65%)
  {
    group: "outlier-check",
    name: "run02-pierce-waveclear",
    build: {
      name: "run02-pierce-waveclear",
      idea: "Run-02 h8-13: piercing wave-clear line + shield/boost (was 91.1%–98.4%)",
      opening: [
        { program: { id: "p1", root: { block: "act.active", charges: rch(6), cost: { block: "res.cost", energy: 45 }, do: [{ block: "del.line", range: 9.5, width: 2.1, speed: 17, affects: ["operative", "drone", "neutral"], hit: { block: "hit.pierce", max: 5, falloff: 1 }, onHit: [{ block: "dmg.direct", amount: { flat: 109, compute: 0.7 }, type: "kinetic" }] }] } } },
        { augment: "weapon" }, { augment: "compute" }, { augment: "rechargeHaste" }, { augment: "compute" },
        { program: { id: "p2", root: { block: "act.active", charges: rch(12), do: [{ block: "del.self", effects: [{ block: "st.boost", stat: "recharge", amount: 0.6, seconds: 5 }, { block: "def.shield", amount: { flat: 90, compute: 0.4 }, seconds: 4 }] }] } } },
      ],
      kit: [],
      plans: [["compute", "weapon", "integrity", "rechargeHaste", "plating", "firewall"]],
      dodge: true,
      uplink: null,
    },
  },
  {
    group: "outlier-check",
    name: "run02-zap-cd-shield",
    build: {
      name: "run02-zap-cd-shield",
      idea: "Run-02 h9-9: 4s zero-cost targeted zap + cd.reduce + boost+shield (was 87.5%)",
      opening: [
        { augment: "weapon" }, { augment: "compute" },
        { program: { id: "p1", root: { block: "act.active", charges: rch(4), do: [{ block: "del.target_enemy", range: 10, affects: ["operative", "drone", "neutral"], effects: [{ block: "dmg.direct", amount: { flat: 45, compute: 0.5 }, type: "tech" }] }, { block: "cd.reduce", scope: "others", seconds: 1.5 }] } } },
        { augment: "rechargeHaste" },
        { program: { id: "p2", root: { block: "act.active", charges: rch(12), do: [{ block: "del.self", effects: [{ block: "st.boost", stat: "recharge", amount: 0.6, seconds: 5 }, { block: "def.shield", amount: { flat: 90, compute: 0.4 }, seconds: 4 }] }] } } },
      ],
      kit: [],
      plans: [["compute", "weapon", "integrity", "rechargeHaste", "plating", "firewall"]],
      dodge: true,
      uplink: null,
    },
  },
  {
    group: "outlier-check",
    name: "run02-circle-siege",
    build: {
      name: "run02-circle-siege",
      idea: "Run-02 h9-5: 4.2m structure-hitting circle + boost+shield (was 96.9%)",
      opening: [
        { augment: "weapon" }, { augment: "compute" },
        { program: { id: "p1", root: { block: "act.active", charges: rch(7), do: [{ block: "del.circle", range: 7.5, radius: 4.2, delay: 0.4, affects: ["operative", "drone", "neutral", "structure"], effects: [{ block: "dmg.direct", amount: 130, pct: 0.05, pctOf: "max", type: "tech" }] }] } } },
        { augment: "rechargeHaste" },
        { program: { id: "p2", root: { block: "act.active", charges: rch(12), do: [{ block: "del.self", effects: [{ block: "st.boost", stat: "recharge", amount: 0.6, seconds: 5 }, { block: "def.shield", amount: { flat: 90, compute: 0.4 }, seconds: 4 }] }] } } },
      ],
      kit: [],
      plans: [["compute", "weapon", "integrity", "rechargeHaste", "plating", "firewall"]],
      dodge: true,
      uplink: null,
    },
  },
  {
    group: "outlier-check",
    name: "run02-standing-lifesteal",
    build: {
      name: "run02-standing-lifesteal",
      idea: "Run-02 h8-2: standing def.lifesteal(15%) + on-hit (was 78.6%)",
      opening: [
        { augment: "weapon" },
        { program: { id: "p1", root: { block: "act.passive", trigger: { block: "trg.on_attack_hit", every: 2, affects: ["operative", "drone", "neutral"], effects: [{ block: "dmg.direct", amount: { flat: 16, weaponPower: 0.3 }, type: "tech" }] } } } },
        { augment: "energy" },
        { program: { id: "p2", root: { block: "act.passive", standing: [{ block: "del.self", effects: [{ block: "def.lifesteal", pct: 0.15, sources: ["basicAttack", "program", "daemon", "dot"] }] }] } } },
      ],
      kit: [],
      plans: [["weapon", "fireRate", "lifesteal", "integrity", "healPower", "plating", "firewall"]],
      dodge: true,
      uplink: null,
    },
  },
  // Run-03 hunt breach regressions (must sit <= 65%)
  {
    group: "outlier-check",
    name: "run03-onhit-double",
    build: {
      name: "run03-onhit-double",
      idea: "Run-03 h9-13: double on-hit HP-scaled kinetic + slow/DoT (was 97.4%)",
      opening: [
        { augment: "weapon" },
        { program: { id: "p1", root: { block: "act.passive", trigger: { block: "trg.on_attack_hit", every: 1, affects: ["operative", "drone", "neutral"], effects: [{ block: "dmg.direct", amount: { flat: 29, maxIntegrity: 0.05 }, type: "kinetic" }] } } } },
        { augment: "plating" },
        { program: { id: "p2", root: { block: "act.passive", trigger: { block: "trg.on_attack_hit", every: 1, affects: ["operative", "drone", "neutral"], effects: [{ block: "cc.slow", pct: 0.35, seconds: 0.85 }, { block: "dmg.dot", amount: { flat: 14, compute: 0.3 }, seconds: 4.5, type: "tech" }] } } } },
      ],
      kit: [],
      plans: [["weapon", "integrity", "plating"]],
      dodge: true,
      uplink: null,
    },
  },
  {
    group: "outlier-check",
    name: "run03-onhit-dot-slow",
    build: {
      name: "run03-onhit-dot-slow",
      idea: "Run-03 h7-15: on-hit slow + HP-scaled 4s DoT (was 95.8%)",
      opening: [
        { augment: "plating" },
        { program: { id: "p1", root: { block: "act.passive", trigger: { block: "trg.on_attack_hit", every: 1, affects: ["operative", "drone", "neutral"], effects: [{ block: "cc.slow", pct: 0.35, seconds: 0.85 }, { block: "dmg.dot", amount: { flat: 15, maxIntegrity: 0.05 }, seconds: 4, type: "tech" }] } } } },
        { augment: "integrity" }, { augment: "weapon" },
      ],
      kit: [],
      plans: [["weapon", "integrity", "plating"]],
      dodge: true,
      uplink: null,
    },
  },
  {
    group: "outlier-check",
    name: "run03-onhit-slow-only",
    build: {
      name: "run03-onhit-slow-only",
      idea: "Run-03 h5-2: permanent on-hit 35% slow + armor stat-ball (was 81.3%)",
      opening: [
        { augment: "plating" },
        { program: { id: "p1", root: { block: "act.passive", trigger: { block: "trg.on_attack_hit", every: 1, affects: ["operative", "drone", "neutral"], effects: [{ block: "cc.slow", pct: 0.35, seconds: 0.85 }] } } } },
        { augment: "integrity" }, { augment: "weapon" },
      ],
      kit: [],
      plans: [["weapon", "integrity", "plating"]],
      dodge: true,
      uplink: null,
    },
  },
  {
    group: "outlier-check",
    name: "run03-onhit-hp-scale",
    build: {
      name: "run03-onhit-hp-scale",
      idea: "Run-03 h8-4: on-hit 29+0.08I kinetic direct (was 78.1%)",
      opening: [
        { augment: "weapon" },
        { program: { id: "p1", root: { block: "act.passive", trigger: { block: "trg.on_attack_hit", every: 1, affects: ["operative", "drone", "neutral"], effects: [{ block: "dmg.direct", amount: { flat: 29, maxIntegrity: 0.08 }, type: "kinetic" }] } } } },
      ],
      kit: [],
      plans: [["compute", "weapon", "integrity", "rechargeHaste", "plating", "firewall"]],
      dodge: true,
      uplink: null,
    },
  },
  // Run-04 hunt breach regressions (must sit <= 65%)
  {
    group: "outlier-check",
    name: "run04-circle-rch-hit",
    build: {
      name: "run04-circle-rch-hit",
      idea: "Run-04 h7-12: del.circle + rch.hit self-recharge loop (was 99.0%–100.0%)",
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
    group: "outlier-check",
    name: "run04-heal-regen",
    build: {
      name: "run04-heal-regen",
      idea: "Run-04 h8-14: def.heal + weapon/integrityRegen/plating plan (was 95.8%)",
      opening: [
        { augment: "weapon" },
        { program: { id: "p1", root: { block: "act.active", charges: { block: "act.charges", max: 2, sources: [{ block: "rch.time", seconds: 13.5 }] }, do: [{ block: "def.heal", amount: { flat: 120, maxIntegrity: 0.11 }, seconds: 0 }] } } },
        { augment: "plating" },
      ],
      kit: [],
      plans: [["weapon", "integrityRegen", "plating"]],
      dodge: true,
      uplink: null,
    },
  },
  {
    group: "outlier-check",
    name: "run04-regen-statball",
    build: {
      name: "run04-regen-statball",
      idea: "Run-04 h10-13: weapon + st.buff(weaponPower) + plating + integrityRegen plan (was 86.5%)",
      opening: [
        { augment: "weapon" },
        { program: { id: "p1", root: { block: "act.passive", standing: [{ block: "st.buff", stat: "weaponPower", amount: 12 }] } } },
        { augment: "plating" },
      ],
      kit: [],
      plans: [["weapon", "integrityRegen", "plating"]],
      dodge: true,
      uplink: null,
    },
  },
  {
    group: "outlier-check",
    name: "run04-buff-regen-thorns",
    build: {
      name: "run04-buff-regen-thorns",
      idea: "Run-04 h11-16: double st.buff(regen) + trg.on_damage_taken thorns (was 93.2%)",
      opening: [
        { augment: "weapon" }, { augment: "mobility" }, { augment: "energy" },
        { program: { id: "p1", root: { block: "act.passive", standing: [{ block: "st.buff", stat: "regen", amount: 6.65 }] } } },
        { augment: "weapon" }, { augment: "mobility" }, { augment: "energy" },
        { program: { id: "p2", root: { block: "act.passive", standing: [{ block: "st.buff", stat: "regen", amount: 10 }] } } },
        { augment: "firewall" }, { augment: "fireRate" }, { augment: "chassis" },
        { program: { id: "p3", root: { block: "act.passive", trigger: { block: "trg.on_damage_taken", sources: ["basicAttack", "program"], effects: [{ block: "dmg.direct", amount: 15 }] } } } },
        { augment: "kineticPen" },
      ],
      kit: [],
      plans: [["weapon", "integrity", "plating"]],
      dodge: true,
      uplink: null,
    },
  },
  {
    group: "outlier-check",
    name: "run04-fw-kpen-plan",
    build: {
      name: "run04-fw-kpen-plan",
      idea: "Run-04 h4-23: shield + on-kill heal + firewall/plating/kineticPen/weapon plan (was 72.9% at 535 Cr)",
      opening: [
        { program: { id: "p1", root: { block: "act.active", charges: { block: "act.charges", max: 1, sources: [{ block: "rch.time", seconds: 44 }, { block: "rch.takedown", count: 1 }] }, do: [{ block: "def.shield", amount: 160, seconds: 3.5 }, { block: "del.self", effects: [{ block: "vis.reveal", seconds: 6 }] }], cost: { block: "res.cost", bandwidth: 40 } } } },
        { augment: "firewall" },
        { program: { id: "p2", root: { block: "act.passive", trigger: { block: "trg.on_kill", on: "kill", at: "self", effects: [{ block: "del.self", effects: [{ block: "def.heal", amount: 80, seconds: 0 }] }] } } } },
        { augment: "integrityRegen" }, { augment: "rechargeHaste" },
      ],
      kit: [],
      plans: [["firewall", "plating", "kineticPen", "weapon"]],
      dodge: true,
      uplink: null,
    },
  },
  {
    group: "outlier-check",
    name: "run04-onhit-hp-low",
    build: {
      name: "run04-onhit-hp-low",
      idea: "Run-04 h3-10: weapon + on-hit 20+0.05I + plating + weapon/integrity/plating (was 72.9%)",
      opening: [
        { augment: "weapon" },
        { program: { id: "p1", root: { block: "act.passive", trigger: { block: "trg.on_attack_hit", every: 1, affects: ["operative", "drone", "neutral"], effects: [{ block: "dmg.direct", amount: { flat: 20, maxIntegrity: 0.05 }, type: "kinetic" }] } } } },
        { augment: "plating" },
      ],
      kit: [],
      plans: [["weapon", "integrity", "plating"]],
      dodge: true,
      uplink: null,
    },
  },
  // Run-05 hunt breach regressions (must sit <= 65%)
  {
    group: "outlier-check",
    name: "run05-ls-shield-plan",
    build: {
      name: "run05-ls-shield-plan",
      idea: "Run-05 h12-3: 35s bw65 shield + lifesteal/plating/kineticPen/weapon plan (was 79.2%)",
      opening: [
        { augment: "weapon" }, { augment: "firewall" }, { augment: "plating" },
        { program: { id: "p1", root: { block: "act.active", charges: { block: "act.charges", max: 1, sources: [{ block: "rch.time", seconds: 35 }, { block: "rch.takedown", count: 1 }] }, do: [{ block: "def.shield", amount: 116, seconds: 5.45 }], cost: { block: "res.cost", bandwidth: 65 } } } },
        { augment: "firewall" },
      ],
      kit: [],
      plans: [["lifesteal", "plating", "kineticPen", "weapon"]],
      dodge: true,
      uplink: null,
    },
  },
  {
    group: "outlier-check",
    name: "run05-fw-shield-plan",
    build: {
      name: "run05-fw-shield-plan",
      idea: "Run-05 h12-10: 35s bw75 shield + firewall/plating/kineticPen/weapon plan (was 74.0%)",
      opening: [
        { program: { id: "p1", root: { block: "act.active", charges: { block: "act.charges", max: 1, sources: [{ block: "rch.time", seconds: 35 }, { block: "rch.takedown", count: 1 }] }, do: [{ block: "def.shield", amount: 160, seconds: 7.25 }], cost: { block: "res.cost", bandwidth: 75 } } } },
        { augment: "weapon" }, { augment: "plating" }, { augment: "firewall" },
      ],
      kit: [],
      plans: [["firewall", "plating", "kineticPen", "weapon"]],
      dodge: true,
      uplink: null,
    },
  },
  {
    group: "outlier-check",
    name: "run05-heal-evasion-fw",
    build: {
      name: "run05-heal-evasion-fw",
      idea: "Run-05 h10-10: heal + evasion + firewall/plating/kineticPen/weapon plan (was 70.3%)",
      opening: [
        { augment: "weapon" },
        { program: { id: "p1", root: { block: "act.active", charges: { block: "act.charges", max: 2, sources: [{ block: "rch.time", seconds: 28 }] }, do: [{ block: "def.heal", amount: 170, seconds: 0 }, { block: "def.evasion", seconds: 2 }] } } },
        { augment: "plating" }, { augment: "firewall" },
      ],
      kit: [],
      plans: [["firewall", "plating", "kineticPen", "weapon"]],
      dodge: true,
      uplink: null,
    },
  },
  // Run-06 hunt breach regressions (must sit <= 65%)
  {
    group: "outlier-check",
    name: "run06-dmg-taken-loop",
    build: {
      name: "run06-dmg-taken-loop",
      idea: "Run-06 h9-15: def.shield + def.heal + rch.damage_taken immortality loop (was 100.0%)",
      opening: [
        { augment: "weapon" }, { augment: "compute" },
        { program: { id: "p1", root: { block: "act.active", charges: { block: "act.charges", max: 1, sources: [{ block: "rch.time", seconds: 80.5 }, { block: "rch.damage_taken", amount: 260, classes: ["enemyOperative", "enemyDrone"] }] }, do: [{ block: "def.shield", amount: 105, seconds: 3.5 }, { block: "def.heal", amount: { flat: 85, maxIntegrity: 0.05 }, seconds: 4 }], cost: { block: "res.cost", energy: 20 } } } },
        { augment: "firewall" },
        { program: { id: "p2", root: { block: "act.active", charges: { block: "act.charges", max: 1, sources: [{ block: "rch.time", seconds: 39.5 }, { block: "rch.takedown", count: 1 }] }, do: [{ block: "def.shield", amount: 133, seconds: 5.45 }], cost: { block: "res.cost", bandwidth: 73.7 } } } },
        { augment: "firewall" }, { augment: "kineticPen" },
      ],
      kit: [],
      plans: [["compute", "weapon", "integrity", "rechargeHaste", "plating", "fireRate"]],
      dodge: true,
      uplink: null,
    },
  },
  {
    group: "outlier-check",
    name: "run06-stance-haste-wp",
    build: {
      name: "run06-stance-haste-wp",
      idea: "Run-06 h7-10: periodic WP buff + last_hit frm.stance(WP/-Plating) + Integrity plan (was 76.6%)",
      opening: [
        { program: { id: "p1", root: { block: "act.passive", trigger: { block: "trg.periodic", seconds: 7, effects: [{ block: "del.self", effects: [{ block: "st.buff", stat: "weaponPower", amount: 30, seconds: 9 }] }] } } } },
        { augment: "bandwidthRegen" }, { augment: "chassis" },
        { program: { id: "p2", root: { block: "act.active", charges: { block: "act.charges", max: 2, sources: [{ block: "rch.time", seconds: 26.5 }, { block: "rch.last_hit", count: 1, classes: ["enemyDrone"] }] }, do: [{ block: "mob.haste", pct: 0.55, seconds: 4 }, { block: "frm.stance", gainStat: "weaponPower", gainAmount: 60, tradeStat: "plating", tradeAmount: 20, seconds: 6 }], cost: { block: "res.cost", energy: 60 } } } },
        { augment: "integrity" },
        { program: { id: "p3", root: { block: "act.passive", trigger: { block: "trg.on_attack_hit", every: 1, affects: ["operative", "drone", "neutral"], effects: [{ block: "del.split", count: 1, spread: 3.5, share: 0.4, speed: 32.25, effects: [{ block: "dmg.direct", amount: 10 }] }] } } } },
        { augment: "integrity" }, { augment: "integrity" },
      ],
      kit: [],
      plans: [["compute", "integrityRegen", "fireRate", "integrity"]],
      dodge: true,
      uplink: null,
    },
  },
  // Run-07 hunt breach regressions (must sit <= 65%)
  {
    group: "outlier-check",
    name: "run07-circle-zone-stack",
    build: {
      name: "run07-circle-zone-stack",
      idea: "Run-07 h4-15: del.circle.effects[wld.zone] 4x zone fan-out exploit (was 78.9%–82.8%)",
      opening: [
        { program: { id: "p1", root: { block: "act.active", charges: rch(9), cost: { block: "res.cost", bandwidth: 45 }, do: [{ block: "del.circle", range: 7, radius: 5, delay: 0, affects: ["operative", "drone", "neutral"], effects: [{ block: "wld.zone", radius: 5, seconds: 3, interval: 0.5, affects: ["operative", "drone", "neutral"], effects: [{ block: "dmg.direct", amount: { flat: 7, compute: 0.5 } }] }] }] } } },
        { augment: "plating" },
      ],
      kit: [],
      plans: [["kineticPen", "integrity", "compute", "weapon", "critChance", "fireRate"]],
      dodge: true,
      uplink: null,
    },
  },
  {
    group: "outlier-check",
    name: "run07-haste-stance-5s",
    build: {
      name: "run07-haste-stance-5s",
      idea: "Run-07 h7-15: 5s permanent mob.haste(55%) + frm.stance(WP 60) + Integrity (was 79.2%)",
      opening: [
        { program: { id: "p1", root: { block: "act.passive", trigger: { block: "trg.periodic", seconds: 7, effects: [{ block: "del.self", effects: [{ block: "st.buff", stat: "weaponPower", amount: 30, seconds: 9 }] }] } } } },
        { program: { id: "p2", root: { block: "act.active", charges: rch(5), cost: { block: "res.cost", energy: 60 }, do: [{ block: "mob.haste", pct: 0.55, seconds: 4 }, { block: "frm.stance", gainStat: "weaponPower", gainAmount: 60, tradeStat: "plating", tradeAmount: 20, seconds: 6 }] } } },
        { augment: "integrity" }, { augment: "integrity" },
      ],
      kit: [],
      plans: [["integrity", "fireRate", "integrityRegen", "weapon"]],
      dodge: true,
      uplink: null,
    },
  },
  // Run-08 hunt breach regressions (must sit <= 65%)
  {
    group: "outlier-check",
    name: "run08-heal-fr-buff",
    build: {
      name: "run08-heal-fr-buff",
      idea: "Run-08 h11-10: instant heal + 0.8 fireRate steroid + weapon/fw/pl/ls plan (was 83.9%)",
      opening: [
        { augment: "weapon" }, { augment: "firewall" }, { augment: "plating" }, { augment: "mobility" },
        { program: { id: "p1", root: { block: "act.active", charges: rch(23.5), cost: { block: "res.cost", energy: 50 }, do: [{ block: "def.heal", amount: { flat: 70, maxIntegrity: 0.08 }, seconds: 0 }, { block: "st.buff", stat: "fireRate", amount: 0.8, seconds: 3.5 }, { block: "del.self", effects: [{ block: "cc.silence", seconds: 4 }] }] } } },
        { program: { id: "p2", root: { block: "act.active", charges: rch(38.5), do: [{ block: "mob.haste", pct: 0.45, seconds: 5 }] } } },
        { augment: "integrity" }, { augment: "integrityRegen" }, { augment: "fireRate" }, { augment: "mobility" }, { augment: "lifesteal" }, { augment: "weapon" },
      ],
      kit: [],
      plans: [["lifesteal", "plating", "kineticPen", "weapon"]],
      dodge: true,
      uplink: "uplink",
    },
  },
  {
    group: "outlier-check",
    name: "run08-circle-root-zone",
    build: {
      name: "run08-circle-root-zone",
      idea: "Run-08 h13-1: delayed 14.1m del.circle[wld.zone[cc.root(0.2)]] + weapon/ls/kpen plan (was 68.8%)",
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
    group: "outlier-check",
    name: "run08-shield-blink-wp",
    build: {
      name: "run08-shield-blink-wp",
      idea: "Run-08 h15-13: bw65 35s shield + int50 distance blink + passive WP40 (was 74.5%)",
      opening: [
        { augment: "weapon" }, { augment: "plating" },
        { program: { id: "p1", root: { block: "act.active", charges: { block: "act.charges", max: 1, sources: [{ block: "rch.time", seconds: 35 }, { block: "rch.takedown", count: 1 }] }, cost: { block: "res.cost", bandwidth: 65 }, do: [{ block: "def.shield", amount: 116, seconds: 5.45 }] } } },
        { program: { id: "p2", root: { block: "act.active", charges: { block: "act.charges", max: 1, sources: [{ block: "rch.distance", metres: 125 }] }, cost: { block: "res.cost", integrity: 50 }, do: [{ block: "mob.blink", distance: 5.5 }] } } },
        { augment: "fireRate" }, { augment: "mobility" }, { augment: "techPen" },
        { program: { id: "p3", root: { block: "act.passive", standing: [{ block: "st.buff", stat: "weaponPower", amount: 40 }] } } },
        { augment: "lifesteal" }, { augment: "weapon" },
      ],
      kit: [],
      plans: [["lifesteal", "plating", "kineticPen", "weapon"]],
      dodge: true,
      uplink: "uplink",
    },
  },
  // Run-09 hunt breach regressions (must sit <= 65%)
  {
    group: "outlier-check",
    name: "run09-double-silence-heal",
    build: {
      name: "run09-double-silence-heal",
      idea: "Run-09 h8-3: 2x self-silencing instant heal + 2.35s fireRate steroid mutual-discount exploit (was 87.0%)",
      opening: [
        { augment: "weapon" }, { augment: "firewall" }, { augment: "plating" }, { augment: "mobility" },
        { program: { id: "p1", root: { block: "act.active", charges: rch(23.5), cost: { block: "res.cost", energy: 50 }, do: [{ block: "def.heal", amount: { flat: 70, maxIntegrity: 0.1 }, seconds: 0 }, { block: "st.buff", stat: "fireRate", amount: 0.8, seconds: 2.35 }, { block: "del.self", effects: [{ block: "cc.silence", seconds: 4 }] }] } } },
        { augment: "integrity" }, { augment: "lifesteal" }, { augment: "weapon" }, { augment: "weapon" }, { augment: "firewall" }, { augment: "plating" }, { augment: "mobility" },
        { program: { id: "p2", root: { block: "act.active", charges: rch(23.5), cost: { block: "res.cost", energy: 50 }, do: [{ block: "def.heal", amount: { flat: 70, maxIntegrity: 0.1 }, seconds: 0 }, { block: "st.buff", stat: "fireRate", amount: 0.8, seconds: 2.35 }, { block: "del.self", effects: [{ block: "cc.silence", seconds: 4 }] }] } } },
        { augment: "integrity" }, { augment: "lifesteal" }, { augment: "weapon" },
      ],
      kit: [],
      plans: [["lifesteal", "plating", "kineticPen", "weapon"]],
      dodge: true,
      uplink: null,
    },
  },
  {
    group: "outlier-check",
    name: "run09-triple-silence-heal",
    build: {
      name: "run09-triple-silence-heal",
      idea: "Run-09 h10-7: 3x self-silencing instant heal + 2.35s/3.5s fireRate steroid exploit (was 85.9%)",
      opening: [
        { augment: "mobility" },
        { program: { id: "p1", root: { block: "act.active", charges: rch(23.5), cost: { block: "res.cost", energy: 44.1 }, do: [{ block: "def.heal", amount: { flat: 62, maxIntegrity: 0.1 }, seconds: 0 }, { block: "st.buff", stat: "fireRate", amount: 0.8, seconds: 2.35 }, { block: "del.self", effects: [{ block: "cc.silence", seconds: 4 }] }] } } },
        { augment: "integrity" }, { augment: "lifesteal" },
        { program: { id: "p2", root: { block: "act.active", charges: rch(23.5), cost: { block: "res.cost", energy: 50 }, do: [{ block: "def.heal", amount: { flat: 70, maxIntegrity: 0.15 }, seconds: 0 }, { block: "st.buff", stat: "fireRate", amount: 0.8, seconds: 3.5 }, { block: "del.self", effects: [{ block: "cc.silence", seconds: 4 }] }] } } },
        { augment: "integrity" },
        { program: { id: "p3", root: { block: "act.active", charges: rch(23.5), cost: { block: "res.cost", energy: 44.1 }, do: [{ block: "def.heal", amount: { flat: 62, maxIntegrity: 0.1 }, seconds: 0 }, { block: "st.buff", stat: "fireRate", amount: 0.8, seconds: 2.35 }, { block: "del.self", effects: [{ block: "cc.silence", seconds: 4 }] }] } } },
        { augment: "lifesteal" }, { augment: "weapon" },
      ],
      kit: [],
      plans: [["lifesteal", "plating", "kineticPen", "weapon"]],
      dodge: true,
      uplink: null,
    },
  },
  {
    group: "outlier-check",
    name: "run09-single-235s-fr",
    build: {
      name: "run09-single-235s-fr",
      idea: "Run-09 h2-17: single instant heal(70+0.1I) + 2.35s fireRate steroid + weapon/ls/kpen plan (was 71.9%)",
      opening: [
        { augment: "weapon" }, { augment: "firewall" }, { augment: "plating" }, { augment: "mobility" },
        { program: { id: "p1", root: { block: "act.active", charges: rch(23.5), cost: { block: "res.cost", energy: 50 }, do: [{ block: "def.heal", amount: { flat: 70, maxIntegrity: 0.1 }, seconds: 0 }, { block: "st.buff", stat: "fireRate", amount: 0.8, seconds: 2.35 }, { block: "del.self", effects: [{ block: "cc.silence", seconds: 4 }] }] } } },
        { augment: "integrity" }, { augment: "lifesteal" }, { augment: "weapon" },
      ],
      kit: [],
      plans: [["lifesteal", "plating", "kineticPen", "weapon"]],
      dodge: true,
      uplink: null,
    },
  },
  // Run-10 hunt breach regressions (must sit <= 65%)
  {
    group: "outlier-check",
    name: "run10-wide-pierce-kin",
    build: {
      name: "run10-wide-pierce-kin",
      idea: "Run-10 h10-13: 3.1m-wide 6s piercing line 109+0.7C kinetic + weapon/integrity/plating (was 88.5%)",
      opening: [
        { program: { id: "p1", root: { block: "act.active", charges: rch(6), cost: { block: "res.cost", bandwidth: 40 }, do: [{ block: "del.line", range: 9.5, width: 3.1, speed: 17, affects: ["operative", "drone", "neutral"], hit: { block: "hit.pierce", max: 6, falloff: 1 }, onHit: [{ block: "dmg.direct", amount: { flat: 109, compute: 0.7 }, type: "kinetic" }] }] } } },
        { augment: "weapon" }, { augment: "weapon" }, { augment: "weapon" },
      ],
      kit: [],
      plans: [["weapon", "integrity", "plating"]],
      dodge: true,
      uplink: null,
    },
  },
  {
    group: "outlier-check",
    name: "run10-wide-pierce-en",
    build: {
      name: "run10-wide-pierce-en",
      idea: "Run-10 h4-17: 2.1m-wide 6s energy piercing line 59+0.8C tech + weapon/integrity/plating (was 87.0%)",
      opening: [
        { program: { id: "p1", root: { block: "act.active", charges: rch(6), cost: { block: "res.cost", energy: 45 }, do: [{ block: "del.line", range: 9.5, width: 2.1, speed: 17, affects: ["operative", "drone", "neutral"], hit: { block: "hit.pierce", max: 5, falloff: 1 }, onHit: [{ block: "dmg.direct", amount: { flat: 59, compute: 0.8 }, type: "tech" }] }] } } },
        { augment: "weapon" }, { augment: "weapon" },
      ],
      kit: [],
      plans: [["weapon", "integrity", "plating"]],
      dodge: true,
      uplink: null,
    },
  },
  {
    group: "outlier-check",
    name: "run10-pickup-heal-pierce",
    build: {
      name: "run10-pickup-heal-pierce",
      idea: "Run-10 h10-10: wld.pickup(range 2)[def.heal(120)] + 2.1m 6s piercing wave-clear (was 84.9%)",
      opening: [
        { augment: "weapon" },
        { program: { id: "p1", root: { block: "act.active", charges: rch(9.5), do: [{ block: "wld.pickup", range: 2, radius: 1.5, seconds: 10, who: "ally", onPickup: [{ block: "def.heal", amount: 120, seconds: 0 }] }] } } },
        { augment: "weapon" },
        { program: { id: "p2", root: { block: "act.active", charges: rch(6), cost: { block: "res.cost", bandwidth: 40 }, do: [{ block: "del.line", range: 9.5, width: 2.1, speed: 17, affects: ["operative", "drone", "neutral"], hit: { block: "hit.pierce", max: 6, falloff: 1 }, onHit: [{ block: "dmg.direct", amount: { flat: 109, compute: 0.7 }, type: "kinetic" }] }] } } },
      ],
      kit: [],
      plans: [["weapon", "integrity", "plating"]],
      dodge: true,
      uplink: "uplink",
    },
  },
  // Run-11 hunt breach regressions (must sit <= 65%)
  {
    group: "outlier-check",
    name: "run11-atpoint-zone-lasthit",
    build: {
      name: "run11-atpoint-zone-lasthit",
      idea: "Run-11 h9-4: last_hit(2) shield+HoT + 2x 5.25s instant 4.5m atPoint slowing zone (was 95.8%)",
      opening: [
        { augment: "weapon" }, { augment: "compute" }, { augment: "weapon" }, { augment: "energy" },
        { program: { id: "p1", root: { block: "act.active", charges: { block: "act.charges", max: 1, sources: [{ block: "rch.last_hit", count: 2, classes: ["enemyDrone"] }] }, cost: { block: "res.cost", energy: 20 }, do: [{ block: "def.shield", amount: 105, seconds: 3.4 }, { block: "def.heal", amount: { flat: 85, maxIntegrity: 0.05 }, seconds: 4 }] } } },
        { augment: "weapon" }, { augment: "critChance" }, { augment: "weapon" }, { augment: "integrity" },
        { program: { id: "p2", root: { block: "act.active", castTime: 0.2, charges: rch(5.25, 2), do: [{ block: "del.circle", range: 7.5, radius: 4.5, delay: 0, affects: ["operative", "drone", "neutral"], atPoint: [{ block: "wld.zone", radius: 4.5, seconds: 4.1, interval: 0.5, affects: ["operative", "drone", "neutral"], effects: [{ block: "dmg.direct", amount: 25 }, { block: "cc.slow", pct: 0.25, seconds: 0.75 }] }] }] } } },
        { augment: "firewall" },
      ],
      kit: [],
      plans: [["compute", "weapon", "integrity", "rechargeHaste", "plating", "fireRate"]],
      dodge: true,
      uplink: null,
    },
  },
  {
    group: "outlier-check",
    name: "run11-atpoint-zone-solo",
    build: {
      name: "run11-atpoint-zone-solo",
      idea: "Run-11 h7-13: 2x 7.5s instant 4.5m del.circle.atPoint[wld.zone(25 dmg + slow)] (was 87.0%)",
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
  {
    group: "outlier-check",
    name: "run11-dmgtaken-hot-wp",
    build: {
      name: "run11-dmgtaken-hot-wp",
      idea: "Run-11 h5-6: shield+4s HoT on damage_taken(260) + weapon/integrity/plating plan (was 82.8%)",
      opening: [
        { augment: "weapon" }, { augment: "compute" }, { augment: "weapon" },
        { program: { id: "p1", root: { block: "act.active", charges: { block: "act.charges", max: 1, sources: [{ block: "rch.time", seconds: 80.5 }, { block: "rch.damage_taken", amount: 260, classes: ["enemyOperative", "enemyDrone"] }] }, cost: { block: "res.cost", energy: 20 }, do: [{ block: "def.shield", amount: 105, seconds: 3.4 }, { block: "def.heal", amount: { flat: 85, maxIntegrity: 0.05 }, seconds: 4 }] } } },
        { augment: "weapon" }, { augment: "critChance" },
      ],
      kit: [],
      plans: [["weapon", "integrity", "plating"]],
      dodge: true,
      uplink: null,
    },
  },
  {
    group: "outlier-check",
    name: "run11-fast445-pierce",
    build: {
      name: "run11-fast445-pierce",
      idea: "Run-11 h8-11: 4.45s 2.5m wide piercing line 50 tech + weapon/integrity/plating (was 83.1%)",
      opening: [
        { program: { id: "p1", root: { block: "act.active", charges: rch(4.45), cost: { block: "res.cost", bandwidth: 65 }, do: [{ block: "del.line", range: 9.5, width: 2.5, speed: 17, affects: ["operative", "drone", "neutral"], hit: { block: "hit.pierce", max: 6, falloff: 1 }, onHit: [{ block: "dmg.direct", amount: 50, type: "tech" }] }] } } },
        { augment: "weapon" }, { augment: "weapon" },
      ],
      kit: [],
      plans: [["weapon", "integrity", "plating"]],
      dodge: true,
      uplink: null,
    },
  },
];

async function main(): Promise<void> {
  const workers = Number(process.env.WORKERS ?? 24);
  const rounds = Number(process.env.ROUNDS ?? 5);
  const out = process.env.OUT ?? "tmp/remote-out/calibration.json";
  const preview = previewFor("backstreet", "1v1");
  const refs = referenceGroup(BUILD_NAMES);

  for (const e of CALIBRATION_PANEL) {
    const augs: Record<string, number> = {};
    const progs = [];
    for (const st of e.build.opening) {
      if ("augment" in st) augs[st.augment] = (augs[st.augment] ?? 0) + 1;
      else if ("program" in st) progs.push(st.program);
    }
    const p = preview.price({ augments: augs, programs: progs });
    if (p < 0) throw new Error(`Invalid build ${e.name}`);
  }

  const t0 = Date.now();
  const pool = createPool({ workers });
  try {
    const results = await evaluateMany(
      pool,
      CALIBRATION_PANEL.map((e) => ({ name: e.name, build: e.build })),
      {
        map: "backstreet",
        mode: "1v1",
        refs,
        sampleMinutes: [3, 6, 10],
        maxMinutes: 35,
        seedBase: 1200,
        minRounds: rounds,
        maxRounds: rounds,
        band: { low: 0.35, high: 0.65 },
        z: 1.96,
      },
    );
    const elapsedSec = ((Date.now() - t0) / 1000).toFixed(1);
    console.log(`\n=== CALIBRATION PANEL (${elapsedSec}s, ${workers} workers, ${rounds} rounds = ${rounds * 16} games/build) ===`);
    const rows = results.map((r, i) => ({
      group: CALIBRATION_PANEL[i].group,
      name: r.name,
      wins: r.wins,
      games: r.games,
      rate: Number((r.rate * 100).toFixed(1)),
      ciLow: Number((r.interval.low * 100).toFixed(1)),
      ciHigh: Number((r.interval.high * 100).toFixed(1)),
      priceAt: r.priceAt.map((x) => Math.round(x)),
    }));
    for (const s of rows) {
      const flag = s.group === "outlier-check"
        ? (s.rate > 65 ? " [OVER]" : " [ok]")
        : (s.rate > 65 ? " [HIGH]" : s.rate < 35 ? " [LOW]" : " [IN-BAND]");
      console.log(
        `  [${s.group.padEnd(13)}] ${s.name.padEnd(25)} ${String(s.wins).padStart(4)}/${s.games} (${s.rate.toFixed(1).padStart(5)}%, CI ${s.ciLow.toFixed(1)}–${s.ciHigh.toFixed(1)}%) price=${JSON.stringify(s.priceAt)}${flag}`,
      );
    }
    mkdirSync("tmp/remote-out", { recursive: true });
    writeFileSync(out, JSON.stringify({ elapsedSec, workers, rounds, rows }, null, 2) + "\n");
  } finally {
    await pool.close();
  }
}

if (process.argv[1]?.endsWith("calibrate.ts")) {
  await main();
}
