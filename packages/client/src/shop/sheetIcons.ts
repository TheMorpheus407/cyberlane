// Pure icon lookup for the shop character sheet. Only icon bindings and universal fallbacks live here;
// everything else on the sheet is driven generically from @cyberlane/sim's catalogue and block registry.
import type { StepKind } from "@cyberlane/sim";
import { PROGRAM_ICONS } from "../programs/focus.ts";
import type { ShopFamily } from "./sheetCopy.ts";

export interface StatIconSpec {
  atlas: "base" | "extra";
  col: number;
  row: number;
}

const STAT_ICONS: Record<string, StatIconSpec> = {
  weapon: { atlas: "base", col: 0, row: 0 },
  fireRate: { atlas: "base", col: 1, row: 0 },
  integrity: { atlas: "base", col: 2, row: 0 },
  plating: { atlas: "base", col: 0, row: 1 },
  firewall: { atlas: "base", col: 1, row: 1 },
  mobility: { atlas: "base", col: 2, row: 1 },
  compute: { atlas: "base", col: 0, row: 2 },
  bandwidth: { atlas: "base", col: 1, row: 2 },
  energy: { atlas: "base", col: 2, row: 2 },
  attackRange: { atlas: "extra", col: 0, row: 0 },
  projectileSpeed: { atlas: "extra", col: 1, row: 0 },
  integrityRegen: { atlas: "extra", col: 2, row: 0 },
  vision: { atlas: "extra", col: 0, row: 1 },
  bandwidthRegen: { atlas: "extra", col: 1, row: 1 },
  energyRegen: { atlas: "extra", col: 2, row: 1 },
  chassis: { atlas: "extra", col: 0, row: 2 },
  resilience: { atlas: "extra", col: 1, row: 2 },

};

/** Dedicated standalone shop icon tiles for Body stats added beyond the two 3x3 atlases. */
const STAT_TILES: Record<string, string> = {
  lifesteal: "shop/lifesteal",
  critchance: "attack/14",
  kineticpen: "attack/02",
  techpen: "attack/15",
  healpower: "control/10",
  rechargehaste: "shop/rch_time",
};

/** Universal fallback cell in stats-extra.webp for any stat added in future core updates. */
export const FALLBACK_STAT_ICON: StatIconSpec = { atlas: "extra", col: 2, row: 2 };

export function statIconTile(statId: string): string | null {
  const norm = statId.toLowerCase().replace(/[^a-z0-9]/g, "");
  return STAT_TILES[norm] ?? null;
}

export function statIconSpec(statId: string): StatIconSpec {
  return STAT_ICONS[statId] ?? FALLBACK_STAT_ICON;
}

export function sectionIconSpec(section: "body" | "programs" | "passives"): StatIconSpec {
  if (section === "body") return { atlas: "extra", col: 0, row: 2 };
  if (section === "programs") return { atlas: "base", col: 0, row: 2 };
  return { atlas: "extra", col: 2, row: 2 };
}

/** Distinct icon tiles for all 18 catalogue passive Daemons so none share an icon in the sheet. */
const PASSIVE_TILES: Record<string, string> = {
  splitfire: "attack/11",
  chargedarc: "attack/08",
  blastcore: "attack/14",
  siphon: "control/16",
  sharpshot: "control/08",
  cryo: "control/01",
  overdrive: "attack/12",
  breach: "attack/15",
  reaper: "attack/16",
  barbedplate: "control/15",
  orbit: "utility/05",
  overclock: "shop/overclock",
  beacon: "attack/05",
  blight: "shop/heal_reduction",
  safetynet: "shop/lifeline",
  arcsurge: "shop/spellblade",
  signalburn: "shop/spellburn",
  trophy: "shop/pickup",
};

/** Dedicated shop tiles for Wave 1-8 blocks, recharge sources, triggers, and conditions. */
const BLOCK_TILES: Record<string, string> = {
  "def.revive": "shop/revive",
  "def.rewind": "shop/rewind",
  "cc.time_stop": "shop/timestop",
  "cc.banish": "shop/banish",
  "frm.stance": "shop/stance",
  "st.steal": "shop/steal",
  "cd.reset": "shop/reset",
  "cc.taunt": "shop/taunt",
  "cc.fear": "shop/fear",
  "cc.charm": "shop/charm",
  "cc.blind": "shop/blind",
  "cc.disarm": "shop/disarm",
  "cc.sleep": "shop/sleep",
  "cc.suppress": "shop/suppress",
  "cc.ground": "shop/ground",
  "cc.tether": "shop/tether",
  "cc.polymorph": "shop/polymorph",
  "cc.break": "shop/break_passive",
  "def.invulnerable": "shop/invulnerable",
  "def.health_floor": "shop/health_floor",
  "def.damage_reduction": "shop/damage_reduction",
  "def.evasion": "shop/evasion",
  "st.heal_reduction": "shop/heal_reduction",
  "dmg.echo": "shop/echo",
  "hit.stick": "shop/sticky",
  "vis.camouflage": "shop/camouflage",
  "vis.disguise": "shop/disguise",
  "wld.decoy": "shop/decoy",
  "wld.smoke": "shop/smoke",
  "ter.brush": "shop/brush",
  "wld.enclosure": "shop/enclosure",
  "wld.clone": "shop/clone",
  "wld.pickup": "shop/pickup",
  "mob.return": "shop/snapback",
  "mob.swap": "shop/swap",
  "mob.carry_ally": "shop/carry_ally",
  "mob.terrain_pass": "shop/terrain_pass",
  "st.boost": "shop/overclock",
  "rch.time": "shop/rch_time",
  "rch.hit": "utility/14",
  "rch.last_hit": "attack/16",
  "rch.takedown": "shop/pickup",
  "rch.damage_taken": "control/15",
  "rch.distance": "utility/01",
  "rch.still": "shop/ground",
  "rch.cover": "shop/brush",
  "rch.catch": "attack/10",
  "trg.on_attack_hit": "utility/14",
  "trg.on_damage_taken": "control/15",
  "trg.periodic": "shop/rch_time",
  "trg.on_kill": "shop/pickup",
  "trg.on_death": "attack/14",
  "trg.on_cast": "shop/spellblade",
  "trg.on_program_hit": "shop/spellburn",
  "trg.low_health": "shop/lifeline",
  "trg.chance": "attack/12",
  "act.recast": "shop/reset",
  "act.stage": "shop/reset",
  "act.charges": "control/09",
  "res.cost": "utility/15",
  "del.delay": "shop/rch_time",
  "cnd.hp": "shop/health_floor",
  "cnd.time_in_state": "shop/rch_time",
  "cnd.target_status": "control/08",
  "cnd.facing": "attack/06",
  "cnd.isolation": "utility/07",
  "cnd.line_of_sight": "utility/07",
  "cnd.distance": "attack/02",
  "cnd.terrain": "shop/brush",
};

const FAMILY_TILES: Record<ShopFamily, string> = {
  damage: "attack/01",
  control: "control/02",
  protection: "control/11",
  mobility: "utility/04",
  vision: "utility/07",
  summons: "utility/08",
  signature: "shop/revive",
  conditions: "shop/rch_time",
  other: PROGRAM_ICONS.fallback,
};

const FIELD_TILES: Record<string, string> = {
  range: "attack/06",
  width: "attack/03",
  radius: "attack/04",
  angle: "attack/03",
  speed: "attack/02",
  max: "control/09",
  seconds: "shop/rch_time",
  distance: "utility/04",
  count: "attack/11",
  spread: "attack/05",
  share: "attack/01",
  jumps: "attack/08",
  jumpRange: "attack/06",
  proc: "utility/14",
  "amount.flat": "attack/01",
  "amount.weaponPower": "utility/14",
  "amount.compute": "utility/15",
  "amount.maxIntegrity": "control/10",
  "amount.plating": "control/11",
  "amount.firewall": "control/14",
  "amount.perStack": "control/09",
  "amount.perMetre": "attack/06",
};

/** Strip numeric instance suffixes ("sharpshot-2" -> "sharpshot") before matching passive icon overrides. */
export function passiveIconTile(programId: string): string | null {
  const base = programId.replace(/-\d+$/, "");
  return PASSIVE_TILES[programId] ?? PASSIVE_TILES[base] ?? null;
}

/** Optional dedicated shop tile for any block (falls back to PROGRAM_ICONS for round16 tiles). */
export function blockIconTile(block: string): string {
  return BLOCK_TILES[block] ?? PROGRAM_ICONS.blocks[block]?.tile ?? PROGRAM_ICONS.fallback;
}

/** Shop-tile override for a Program (used when its primary mechanic has a dedicated shop tile). */
export function programShopTile(programId: string, mainBlock: string | null, isPassive: boolean): string | null {
  if (isPassive) {
    const p = passiveIconTile(programId);
    if (p) return p;
  }
  if (mainBlock && BLOCK_TILES[mainBlock]) return BLOCK_TILES[mainBlock];
  return null;
}

export function familyIconTile(family: ShopFamily): string {
  return FAMILY_TILES[family] ?? PROGRAM_ICONS.fallback;
}

/** Icon tiles per scaling stat suffix so any future `<param>.<stat>` scaling step gets a matching icon. */
const SCALING_STAT_TILES: Record<string, string> = {
  weapon: "utility/14",
  weaponpower: "utility/14",
  firerate: "attack/12",
  attackrange: "attack/06",
  projectilespeed: "attack/02",
  integrity: "control/10",
  maxintegrity: "control/10",
  integrityregen: "shop/lifeline",
  plating: "control/11",
  firewall: "control/14",
  chassis: "shop/enclosure",
  resilience: "shop/invulnerable",
  mobility: "utility/01",
  vision: "utility/07",
  compute: "utility/15",
  bandwidth: "shop/overclock",
  bandwidthregen: "shop/rch_time",
  energy: "attack/08",
  energyregen: "shop/reset",
  lifesteal: "shop/lifesteal",
  perstack: "control/09",
  permetre: "attack/06",
};

export function stepIconTile(block: string, field: string, kind: StepKind): string {
  if (
    kind === "blockAdd"
    || kind === "blockRemove"
    || kind === "shape"
    || kind === "activation"
    || kind === "hitRule"
    || kind === "sourceAdd"
    || kind === "conditionWrap"
  ) {
    return blockIconTile(block);
  }
  if (kind === "scaling") {
    const suffix = (field.includes(".") ? field.slice(field.indexOf(".") + 1) : field).toLowerCase().replace(/[^a-z0-9]/g, "");
    return STAT_TILES[suffix] ?? SCALING_STAT_TILES[suffix] ?? FIELD_TILES[field] ?? PROGRAM_ICONS.fallback;
  }
  if (field === "amount.flat") {
    return BLOCK_TILES[block] ?? PROGRAM_ICONS.blocks[block]?.tile ?? "attack/01";
  }
  return FIELD_TILES[field] ?? BLOCK_TILES[block] ?? PROGRAM_ICONS.blocks[block]?.tile ?? PROGRAM_ICONS.fallback;
}
