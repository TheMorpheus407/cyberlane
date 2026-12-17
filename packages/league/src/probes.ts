// Probes: the question "is this Program worth its Credits?" asked one Program at a time.
//
// A probe is a build of Augments with exactly one Program bought first; its twin is the same Augment order
// without the Program. Both are played by the generic script. If the Program is priced at what it returns, the
// probe wins half of its matches against its twin: the Credits it spent on the Program are Credits its twin
// spent on Augments. A probe that wins clearly more is too cheap, one that wins clearly less too dear, in the
// only currency a price has: what else the Credits would have bought.
//
// The probes cover the classes of the price function with one plain representative each (a cast on a unit, a
// line shot, a piercing shot, a ground zone, an area around the owner, control of each kind, a shield, a heal,
// movement, on-hit Daemons, timed buffs, always-on stats) and, for the question how deliveries relate, the same
// effect in several deliveries. Amounts are flat, so that a probe does not depend on an Augment order that
// feeds it. Run with `scripts.ts probes`.
import type { BuildSpec } from "@cyberlane/botclient";
import { UPLINK } from "@cyberlane/botclient";
import type { ProgramDef } from "@cyberlane/sim";

function time(seconds: number, max = 1): unknown {
  return { block: "act.charges", max, sources: [{ block: "rch.time", seconds }] };
}

function active(id: string, seconds: number, cost: Record<string, number>, effects: unknown[], castTime = 0): ProgramDef {
  return { id, name: id, root: { block: "act.active", ...(castTime > 0 ? { castTime } : {}), charges: time(seconds), cost: { block: "res.cost", ...cost }, do: effects } };
}

const HIT = { block: "dmg.direct", amount: 150 };
const OPERATIVES = ["operative"];

/** The Programs of the probes, by probe name. */
export const PROBE_PROGRAMS: Record<string, ProgramDef> = {
  // ---- one effect, several deliveries: 150 damage every 8 s for 45 Bandwidth
  "hit-target": active("p", 8, { bandwidth: 45 }, [{ block: "del.target_enemy", range: 8, affects: OPERATIVES, effects: [HIT] }]),
  // The same cast on a unit from nearer and from further: what reach is worth (the reference range is 8 m).
  "hit-target-6": active("p", 8, { bandwidth: 45 }, [{ block: "del.target_enemy", range: 6, affects: OPERATIVES, effects: [HIT] }]),
  "hit-target-11": active("p", 8, { bandwidth: 45 }, [{ block: "del.target_enemy", range: 11, affects: OPERATIVES, effects: [HIT] }]),
  "hit-target-14": active("p", 8, { bandwidth: 45 }, [{ block: "del.target_enemy", range: 14, affects: OPERATIVES, effects: [HIT] }]),
  "hit-line": active("p", 8, { bandwidth: 45 }, [{ block: "del.line", range: 13, width: 1.2, speed: 26, affects: OPERATIVES, onHit: [HIT] }], 0.1),
  "hit-line-slow": active("p", 8, { bandwidth: 45 }, [{ block: "del.line", range: 13, width: 1.6, speed: 16, affects: OPERATIVES, onHit: [HIT] }], 0.25),
  "hit-circle": active("p", 8, { bandwidth: 45 }, [{ block: "del.circle", range: 10, radius: 2.2, delay: 0.5, affects: OPERATIVES, effects: [HIT] }]),
  "hit-nova": active("p", 8, { bandwidth: 45 }, [{ block: "del.nova", radius: 4, affects: OPERATIVES, effects: [HIT] }]),
  // ---- control on a unit and by shot
  "stun-target": active("p", 12, { bandwidth: 50 }, [{ block: "del.target_enemy", range: 8, affects: OPERATIVES, effects: [{ block: "cc.stun", seconds: 1 }, { block: "dmg.direct", amount: 40 }] }]),
  "root-line": active("p", 10, { bandwidth: 40 }, [{ block: "del.line", range: 11, width: 1.6, speed: 24, affects: OPERATIVES, onHit: [{ block: "cc.root", seconds: 1.4 }, { block: "dmg.direct", amount: 40 }] }], 0.15),
  "slow-target": active("p", 9, { bandwidth: 40 }, [{ block: "del.target_enemy", range: 8, affects: OPERATIVES, effects: [{ block: "cc.slow", pct: 0.4, seconds: 2.5 }, { block: "dmg.direct", amount: 60 }] }]),
  // ---- damage over time, an execute
  "dot-target": active("p", 8, { bandwidth: 45 }, [{ block: "del.target_enemy", range: 8, affects: OPERATIVES, effects: [{ block: "dmg.dot", amount: 40, seconds: 4 }] }]),
  // ---- waves: a piercing shot, a ground zone, an area around the owner
  "wave-pierce": active("p", 9, { bandwidth: 45 }, [{ block: "del.line", range: 14, width: 1.6, speed: 22, hit: { block: "hit.pierce", max: 6, falloff: 0.85 }, onHit: [{ block: "dmg.direct", amount: 80 }] }], 0.2),
  "wave-zone": active("p", 10, { bandwidth: 50 }, [{ block: "del.circle", range: 11, radius: 2.6, delay: 0.4, atPoint: [{ block: "wld.zone", radius: 2.6, seconds: 3, interval: 0.5, effects: [{ block: "dmg.direct", amount: 16 }] }] }]),
  "wave-nova": active("p", 9, { bandwidth: 40 }, [{ block: "del.nova", radius: 3.5, effects: [{ block: "dmg.direct", amount: 70 }] }]),
  // ---- protection and movement
  shield: active("p", 12, { bandwidth: 40 }, [{ block: "def.shield", amount: 140, seconds: 4 }]),
  heal: active("p", 14, { bandwidth: 50 }, [{ block: "def.heal", amount: 150, seconds: 3 }]),
  dash: active("p", 14, { energy: 40 }, [{ block: "mob.dash", distance: 7, speed: 35 }]),
  haste: active("p", 16, { energy: 30 }, [{ block: "mob.haste", pct: 0.4, seconds: 3 }]),
  // ---- the way home: is the Uplink a purchase like any other, or one that every build has to make?
  uplink: UPLINK,
  // ---- attacks: Daemons, a timed buff, empowered attacks
  "onhit-all": { id: "p", name: "p", root: { block: "act.passive", trigger: { block: "trg.on_attack_hit", effects: [{ block: "dmg.direct", amount: 20 }] } } },
  "onhit-operative": { id: "p", name: "p", root: { block: "act.passive", trigger: { block: "trg.on_attack_hit", affects: OPERATIVES, effects: [{ block: "dmg.direct", amount: 30 }] } } },
  "buff-firerate": active("p", 14, { energy: 40 }, [{ block: "st.buff", stat: "fireRate", amount: 0.6, seconds: 4 }]),
  empower: active("p", 9, { energy: 40 }, [{ block: "del.attack", count: 3, window: 6, onHit: [{ block: "dmg.direct", type: "kinetic", amount: 70 }] }]),
  // ---- always on: regeneration at two sizes (the coefficient regenPerPoint), and a stat an Augment also sells
  "regen-4": { id: "p", name: "p", root: { block: "act.passive", standing: [{ block: "st.buff", stat: "regen", amount: 4 }] } },
  "regen-10": { id: "p", name: "p", root: { block: "act.passive", standing: [{ block: "st.buff", stat: "regen", amount: 10 }] } },
  "passive-weapon": { id: "p", name: "p", root: { block: "act.passive", standing: [{ block: "st.buff", stat: "weaponPower", amount: 30 }] } },
};

/**
 * Augment orders of the twins. "aug" is the first plan of the default bots. "scaled" is the order of the builds
 * the searches kept finding: Compute in every second place, which makes a Program that scales with it grow
 * through the match. Its probes ask what the flat ones cannot: is a scaling Program worth what it costs as the
 * build grows?
 */
export const PROBE_PLANS: Record<string, string[]> = {
  aug: ["weapon", "integrity", "weapon", "fireRate", "plating"],
  scaled: ["compute", "integrity", "compute", "weapon", "plating", "bandwidth"],
};

function scaledZone(affects: string[] | null): ProgramDef {
  const zone = { block: "wld.zone", radius: 1.85, seconds: 4.55, interval: 0.7, ...(affects ? { affects } : {}), effects: [{ block: "dmg.direct", amount: { flat: 8, compute: 0.1 } }] };
  return active("p", 10, { bandwidth: 79 }, [{ block: "del.circle", range: 11, radius: 2.6, delay: 0.4, atPoint: [zone] }]);
}

/**
 * Probes of the "scaled" twin: the zone of the wave specialists (docs/design/league/wave-specialists.json) whole
 * and restricted to one class of units, and a cast on a unit and a line shot that scale with Compute.
 */
export const SCALED_PROGRAMS: Record<string, ProgramDef> = {
  zone: scaledZone(null),
  "zone-drones": scaledZone(["drone", "neutral"]),
  "zone-operatives": scaledZone(["operative"]),
  "hit-target": active("p", 8, { bandwidth: 45 }, [{ block: "del.target_enemy", range: 8, affects: OPERATIVES, effects: [{ block: "dmg.direct", amount: { flat: 110, compute: 0.8 } }] }]),
  "hit-line": active("p", 5, { bandwidth: 25 }, [{ block: "del.line", range: 13, width: 1.2, speed: 26, affects: OPERATIVES, onHit: [{ block: "dmg.direct", amount: { flat: 70, compute: 0.6 } }] }], 0.1),
};

/**
 * Augment probes: the twin's order with levels of one Augment bought first, against the twin. They ask the
 * same question of an Augment's price as the Program probes do of a Program's (mobility: the coefficient moveShare).
 */
export const PROBE_AUGMENTS: Record<string, string[]> = {
  "mobility-2": ["mobility", "mobility"],
  "mobility-4": ["mobility", "mobility", "mobility", "mobility"],
  "plating-3": ["plating", "plating", "plating"],
  "plating-6": ["plating", "plating", "plating", "plating", "plating", "plating"],
  "firewall-3": ["firewall", "firewall", "firewall"],
  "integrity-3": ["integrity", "integrity", "integrity"],
  "weapon-3": ["weapon", "weapon", "weapon"],
  "firerate-3": ["fireRate", "fireRate", "fireRate"],
  "compute-3": ["compute", "compute", "compute"],
  "bandwidth-3": ["bandwidth", "bandwidth", "bandwidth"],
};

function build(name: string, opening: BuildSpec["opening"], plan: string[]): BuildSpec {
  return { name, idea: "probe", opening, kit: [], plans: [plan], dodge: true, uplink: null };
}

/** Every probe and every twin as a build, by name: "<twin>" and "<twin>+<probe>". */
export function probeBook(twins: string[] = Object.keys(PROBE_PLANS)): Record<string, BuildSpec> {
  const book: Record<string, BuildSpec> = {};
  for (const twin of twins) {
    const plan = PROBE_PLANS[twin];
    if (twin === "scaled") {
      // Twin and probes own an Uplink and two levels of Compute, as the builds they are taken from do.
      const start: BuildSpec["opening"] = [{ program: UPLINK }, { augment: "compute" }];
      const withUplink = (name: string, opening: BuildSpec["opening"]): BuildSpec => ({ ...build(name, opening, plan), uplink: "uplink" });
      book[twin] = withUplink(twin, [...start, { augment: "compute" }]);
      for (const probe of Object.keys(SCALED_PROGRAMS)) book[`${twin}+${probe}`] = withUplink(`${twin}+${probe}`, [...start, { program: SCALED_PROGRAMS[probe] }, { augment: "compute" }]);
      continue;
    }
    book[twin] = build(twin, [], plan);
    for (const probe of Object.keys(PROBE_PROGRAMS)) book[`${twin}+${probe}`] = build(`${twin}+${probe}`, [{ program: PROBE_PROGRAMS[probe] }], plan);
    for (const probe of Object.keys(PROBE_AUGMENTS)) {
      // A bot continues its Augment order at the place its number of levels points to. The probe's order is
      // turned by the levels it bought first, so that after them it buys exactly what its twin buys, in the
      // same order: the first exploratory run without this compared two different orders, and a probe of 44
      // Credits lost two matches in three.
      const levels = PROBE_AUGMENTS[probe];
      const turned = plan.map((_, i) => plan[(((i - levels.length) % plan.length) + plan.length) % plan.length]);
      book[`${twin}+${probe}`] = build(`${twin}+${probe}`, levels.map((augment) => ({ augment })), turned);
    }
  }
  return book;
}

/** The twin of a probe: the part of its name before the "+". */
export function twinOf(name: string): string {
  return name.split("+")[0];
}
