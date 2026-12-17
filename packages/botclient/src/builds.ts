// The builds of the league's first comparison: six ways to spend Credits on Programs, one build without
// Programs that dodges, and one without Programs that does not. Each build is a list of purchases in order,
// the tactics for its Programs, and the Augments it keeps buying afterwards.
//
// These builds exist to test the price function, not to be good: each leans on one idea so that a wrong price
// for that idea shows up as a win rate out of line with the build's price.
import type { ProgramDef } from "@cyberlane/sim";
import type { KitEntry } from "./kit.ts";
import type { Step } from "./shop.ts";

export interface BuildSpec {
  name: string;
  /** What the build is meant to show. */
  idea: string;
  opening: Step[];
  /** Hand-written casting rules; used only with `tactic: "kit"`. */
  kit: KitEntry[];
  /** How the bot casts: by reading the definitions (the default), or by the hand-written kit. */
  tactic?: "generic" | "kit";
  /** Augment orders the persona draws from once the opening is bought. */
  plans: string[][];
  /** Steps out of everything it can see coming. */
  dodge: boolean;
  /** Id of the Program that takes it home, if it has one. */
  uplink: string | null;
  /**
   * Only read by the generic script package (content/scripts/bot-generic): overrides of the pilot's style
   * (retreat_at, standoff, siege_seconds, ...), a number or a [low, high] range each. The TypeScript bots ignore it.
   */
  style?: Record<string, number | boolean | [number, number]>;
}

function time(seconds: number, max = 1): unknown {
  return { block: "act.charges", max, sources: [{ block: "rch.time", seconds }] };
}

/** The Uplink: a channel that takes the bot back to its base. Cheap; any damage ends it. */
export const UPLINK: ProgramDef = {
  id: "uplink",
  name: "Uplink",
  root: { block: "act.channel", seconds: 4, breaksOnDamage: true, charges: time(40), onComplete: [{ block: "mob.teleport", to: "base" }] },
};

// ---- 1. skillshot poke ------------------------------------------------------------------------------------------

const NEEDLE: ProgramDef = {
  id: "needle",
  name: "Needle",
  root: {
    block: "act.active",
    castTime: 0.1,
    charges: time(6),
    cost: { block: "res.cost", bandwidth: 25 },
    do: [{ block: "del.line", range: 13, width: 1.2, speed: 26, onHit: [{ block: "dmg.direct", amount: { flat: 60, compute: 0.6 } }] }],
  },
};

const LANCE: ProgramDef = {
  id: "lance",
  name: "Lance",
  root: {
    block: "act.active",
    castTime: 0.2,
    charges: time(9),
    cost: { block: "res.cost", bandwidth: 45 },
    do: [
      {
        block: "del.line",
        range: 14,
        width: 1.6,
        speed: 22,
        hit: { block: "hit.pierce", max: 6, falloff: 0.85 },
        onHit: [{ block: "dmg.direct", amount: { flat: 60, compute: 0.5 } }, { block: "cc.slow", pct: 0.3, seconds: 1.5 }],
      },
    ],
  },
};

// ---- 2. targeted burst with a stun ------------------------------------------------------------------------------

const LOCK: ProgramDef = {
  id: "lock",
  name: "Lock",
  root: {
    block: "act.active",
    charges: time(30),
    cost: { block: "res.cost", bandwidth: 90 },
    do: [{ block: "del.target_enemy", range: 8, affects: ["operative"], effects: [{ block: "cc.stun", seconds: 0.8 }, { block: "dmg.direct", amount: 10 }] }],
  },
};

const SPIKE: ProgramDef = {
  id: "spike",
  name: "Spike",
  root: {
    block: "act.active",
    charges: time(8),
    cost: { block: "res.cost", bandwidth: 45 },
    do: [{ block: "del.target_enemy", range: 8, affects: ["operative"], effects: [{ block: "dmg.direct", amount: { flat: 115, compute: 0.8 } }] }],
  },
};

// ---- 3. on-hit carrier ------------------------------------------------------------------------------------------

const STING: ProgramDef = {
  id: "sting",
  name: "Sting",
  root: { block: "act.passive", trigger: { block: "trg.on_attack_hit", effects: [{ block: "dmg.direct", amount: { flat: 12, weaponPower: 0.12 } }] } },
};

const THIRD: ProgramDef = {
  id: "third",
  name: "Third Strike",
  root: {
    block: "act.passive",
    trigger: { block: "trg.on_attack_hit", every: 3, affects: ["operative", "neutral"], effects: [{ block: "dmg.direct", type: "override", pctOf: "max", pct: 0.05 }] },
  },
};

const QUICKEN: ProgramDef = {
  id: "quicken",
  name: "Quicken",
  root: { block: "act.active", charges: time(14), cost: { block: "res.cost", energy: 40 }, do: [{ block: "st.buff", stat: "fireRate", amount: 0.6, seconds: 4 }] },
};

// ---- 4. tank with shield and heal -------------------------------------------------------------------------------

const BULWARK: ProgramDef = {
  id: "bulwark",
  name: "Bulwark",
  root: { block: "act.active", charges: time(12), cost: { block: "res.cost", bandwidth: 40 }, do: [{ block: "def.shield", amount: { flat: 60, maxIntegrity: 0.08 }, seconds: 4 }] },
};

const PATCH: ProgramDef = {
  id: "patch",
  name: "Patch",
  root: { block: "act.active", charges: time(14), cost: { block: "res.cost", bandwidth: 50 }, do: [{ block: "def.heal", amount: { flat: 60, maxIntegrity: 0.1 }, seconds: 3 }] },
};

// ---- 5. dash assassin -------------------------------------------------------------------------------------------

const LUNGE: ProgramDef = {
  id: "lunge",
  name: "Lunge",
  root: {
    block: "act.active",
    charges: time(13),
    cost: { block: "res.cost", energy: 50 },
    do: [
      {
        block: "del.target_enemy",
        range: 7,
        affects: ["operative"],
        effects: [{ block: "mob.dash", distance: 7, speed: 40, toward: "target" }, { block: "dmg.direct", type: "kinetic", amount: { flat: 15, weaponPower: 0.6 } }],
      },
    ],
  },
};

const FINISH: ProgramDef = {
  id: "finish",
  name: "Finish",
  root: {
    block: "act.active",
    charges: time(10),
    cost: { block: "res.cost", energy: 30 },
    do: [
      {
        block: "del.target_enemy",
        range: 6,
        affects: ["operative"],
        effects: [
          { block: "cnd.hp", below: 0.4, then: [{ block: "dmg.direct", type: "kinetic", amount: { flat: 140, weaponPower: 1 } }], else: [{ block: "dmg.direct", type: "kinetic", amount: 40 }] },
        ],
      },
    ],
  },
};

const SLIP: ProgramDef = {
  id: "slip",
  name: "Slip",
  root: { block: "act.active", charges: time(14), cost: { block: "res.cost", energy: 40 }, do: [{ block: "mob.dash", distance: 7, speed: 35 }] },
};

// ---- 6. zone control --------------------------------------------------------------------------------------------

const MIRE: ProgramDef = {
  id: "mire",
  name: "Mire",
  root: {
    block: "act.active",
    charges: time(10),
    cost: { block: "res.cost", bandwidth: 50 },
    do: [
      {
        block: "del.circle",
        range: 11,
        radius: 2.6,
        delay: 0.4,
        atPoint: [
          {
            block: "wld.zone",
            radius: 2.6,
            seconds: 3,
            interval: 0.5,
            effects: [{ block: "dmg.direct", amount: { flat: 8, compute: 0.1 } }, { block: "cc.slow", pct: 0.3, seconds: 0.75 }],
          },
        ],
      },
    ],
  },
};

const PULSE: ProgramDef = {
  id: "pulse",
  name: "Pulse",
  root: {
    block: "act.active",
    charges: time(15),
    cost: { block: "res.cost", bandwidth: 40 },
    do: [{ block: "del.nova", radius: 3.5, effects: [{ block: "dmg.direct", amount: { flat: 40, compute: 0.4 } }, { block: "cc.knockback", distance: 2 }] }],
  },
};

const M1_PLANS: string[][] = [
  ["weapon", "integrity", "weapon", "fireRate", "plating"],
  ["weapon", "weapon", "fireRate", "integrity", "plating"],
  ["integrity", "weapon", "plating", "weapon", "fireRate", "mobility"],
];

export const BUILDS: Record<string, BuildSpec> = {
  poke: {
    name: "poke",
    idea: "Skillshots from range: cheap delivery that a dodging opponent can leave.",
    opening: [{ program: NEEDLE }, { program: UPLINK }, { augment: "compute" }, { program: LANCE }, { augment: "compute" }, { augment: "integrity" }],
    kit: [
      { id: "needle", use: "shot", range: 13, speed: 26, windup: 0.1, bandwidth: 25 },
      { id: "lance", use: "shot", range: 14, speed: 22, windup: 0.2, bandwidth: 45, farm: true },
    ],
    plans: [["compute", "integrity", "compute", "bandwidth", "weapon", "plating"]],
    dodge: false,
    uplink: "uplink",
  },
  burst: {
    name: "burst",
    idea: "Instant targeted hard control and damage: nothing to dodge, priced as the expensive case.",
    opening: [{ program: SPIKE }, { program: UPLINK }, { augment: "compute" }, { program: LOCK }, { augment: "integrity" }],
    kit: [
      { id: "lock", use: "target", range: 8, bandwidth: 90 },
      { id: "spike", use: "target", range: 8, bandwidth: 45 },
    ],
    plans: [["compute", "integrity", "compute", "weapon", "plating", "bandwidth"]],
    dodge: false,
    uplink: "uplink",
  },
  onhit: {
    name: "onhit",
    idea: "Daemons on basic attacks plus fire rate: value that multiplies with the Augments.",
    opening: [{ program: STING }, { augment: "integrity" }, { program: UPLINK }, { augment: "fireRate" }, { program: THIRD }, { augment: "integrity" }, { program: QUICKEN }],
    kit: [{ id: "quicken", use: "buff", range: 6, energy: 40 }],
    plans: [["fireRate", "weapon", "integrity", "fireRate", "plating", "weapon"]],
    dodge: false,
    uplink: "uplink",
  },
  tank: {
    name: "tank",
    idea: "Shield and healing on top of Integrity: defences priced as if always in time.",
    opening: [{ program: BULWARK }, { augment: "integrity" }, { program: UPLINK }, { program: PATCH }, { augment: "plating" }],
    kit: [
      { id: "bulwark", use: "shield", range: 0, bandwidth: 40, below: 0.85 },
      { id: "patch", use: "heal", range: 0, bandwidth: 50, below: 0.6 },
    ],
    plans: [["integrity", "weapon", "plating", "integrity", "firewall", "weapon"]],
    dodge: false,
    uplink: "uplink",
  },
  assassin: {
    name: "assassin",
    idea: "A targeted dash and a finisher: mobility priced as a defence, used as an attack.",
    opening: [{ program: LUNGE }, { augment: "weapon" }, { program: UPLINK }, { program: FINISH }, { program: SLIP }],
    kit: [
      { id: "finish", use: "target", range: 6, energy: 30, below: 0.4 },
      { id: "lunge", use: "gapclose", range: 7, energy: 50 },
      { id: "slip", use: "escape", range: 0, energy: 40 },
    ],
    plans: [["weapon", "weapon", "integrity", "mobility", "weapon", "fireRate"]],
    dodge: false,
    uplink: "uplink",
  },
  zone: {
    name: "zone",
    idea: "Ground areas and a push: effects that a moving target leaves quickly.",
    // Pulse first: since balance round 2 (the ground of a zone and a slow cost twice as much) Mire costs about
    // twice the starting Credits.
    opening: [{ program: PULSE }, { program: UPLINK }, { augment: "compute" }, { program: MIRE }, { augment: "integrity" }],
    kit: [
      { id: "pulse", use: "nova", range: 3.5, bandwidth: 40 },
      { id: "mire", use: "circle", range: 11, delay: 0.4, bandwidth: 50, farm: true },
    ],
    plans: [["compute", "integrity", "compute", "bandwidth", "plating", "weapon"]],
    dodge: false,
    uplink: "uplink",
  },
  dodger: {
    name: "dodger",
    idea: "No Programs. Buys Augments and leaves every shot, wind-up and zone that geometry lets it leave.",
    opening: [],
    kit: [],
    plans: M1_PLANS,
    dodge: true,
    uplink: null,
  },
  augments: {
    name: "augments",
    idea: "No Programs and no dodging: the M1 laner, as the baseline.",
    opening: [],
    kit: [],
    plans: M1_PLANS,
    dodge: false,
    uplink: null,
  },
};

/** The names of the builds in the order of the comparison table. */
export const BUILD_NAMES: string[] = ["poke", "burst", "onhit", "tank", "assassin", "zone", "dodger", "augments"];
