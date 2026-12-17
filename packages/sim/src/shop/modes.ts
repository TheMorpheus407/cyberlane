// Mode / enum switch steps for blocks whose behaviour branches on an enum parameter
// (damage type including Override true damage, % target Integrity modes, echo damage source, cleanse scope).
import type { ProgramDef } from "../programs/types.ts";
import type { CompiledShopBase } from "./format.ts";
import { validateProgramTransform } from "./format.ts";
import type { VisitedNode } from "./tree.ts";
import { cloneJson, nodeAtPath } from "./tree.ts";
import type { CatalogueStep, PlainNode } from "./types.ts";

interface ModeOption {
  value: string;
  label: string;
  apply?: (node: PlainNode, block: string) => void;
}

const DAMAGE_TYPES: ModeOption[] = [
  { value: "kinetic", label: "Kinetic" },
  { value: "tech", label: "Tech" },
  { value: "override", label: "Override (true)" },
];

const PCT_OF_MODES: ModeOption[] = [
  {
    value: "none",
    label: "No % Integrity",
    apply(node, block) {
      node.pct = 0;
      if (node.scale && typeof node.scale === "object" && !Array.isArray(node.scale)) {
        const sc = node.scale as Record<string, unknown>;
        delete sc.pct;
        if (Object.keys(sc).length === 0) delete node.scale;
      }
      const amt = node.amount;
      const empty =
        amt === undefined ||
        amt === 0 ||
        (typeof amt === "object" &&
          amt !== null &&
          Object.values(amt as Record<string, unknown>).every((x) => typeof x !== "number" || x === 0));
      if (empty) node.amount = block === "dmg.dot" ? 10 : 20;
    },
  },
  {
    value: "max",
    label: "% max Integrity",
    apply(node, block) {
      if (typeof node.pct !== "number" || node.pct <= 0) node.pct = block === "dmg.dot" ? 0.02 : 0.04;
    },
  },
  {
    value: "current",
    label: "% current Integrity",
    apply(node, block) {
      if (typeof node.pct !== "number" || node.pct <= 0) node.pct = block === "dmg.dot" ? 0.02 : 0.04;
    },
  },
  {
    value: "missing",
    label: "% missing Integrity",
    apply(node, block) {
      if (typeof node.pct !== "number" || node.pct <= 0) node.pct = block === "dmg.dot" ? 0.02 : 0.04;
    },
  },
];

const ECHO_SOURCES: ModeOption[] = [
  { value: "owner", label: "Own damage" },
  { value: "team", label: "Team damage" },
];

const CLEANSE_SCOPES: ModeOption[] = [
  { value: "cc", label: "Cleanse CC" },
  { value: "all", label: "Cleanse all" },
];

const KILL_EVENTS: ModeOption[] = [
  { value: "kill", label: "On kill" },
  { value: "takedown", label: "On takedown" },
  { value: "last_hit", label: "On last hit" },
];

const CHANCE_EVENTS: ModeOption[] = [
  { value: "attack", label: "On basic attack" },
  { value: "program_hit", label: "On Program hit" },
  { value: "damage_taken", label: "On damage taken" },
];

const TARGET_STATUSES: ModeOption[] = [
  { value: "cc", label: "Under CC" },
  { value: "slow", label: "Slowed" },
  { value: "stun", label: "Stunned" },
  { value: "root", label: "Rooted" },
  { value: "dot", label: "Burning / DoT" },
  { value: "shield", label: "Shielded" },
  { value: "vulnerable", label: "Vulnerable" },
  { value: "heal_reduction", label: "Heal reduced" },
  { value: "any_debuff", label: "Any debuff" },
];

const FACING_MODES: ModeOption[] = [
  { value: "behind", label: "From behind" },
  { value: "front", label: "From front" },
  { value: "facing_caster", label: "Facing caster" },
];

const TERRAIN_MODES: ModeOption[] = [
  { value: "wall", label: "Near wall" },
  { value: "cover", label: "In cover" },
];

const DISGUISE_ROLES: ModeOption[] = [
  { value: "melee", label: "Melee Drone" },
  { value: "ranged", label: "Ranged Drone" },
  { value: "siege", label: "Siege Drone" },
];

const DASH_DIRECTIONS: ModeOption[] = [
  { value: "aim", label: "Toward aim" },
  { value: "target", label: "Toward target" },
  { value: "away", label: "Away from aim" },
];

const PICKUP_WHO: ModeOption[] = [
  { value: "self", label: "Self only" },
  { value: "ally", label: "Allies" },
  { value: "any", label: "Anyone" },
];

const STOPS_MODES: ModeOption[] = [
  { value: "none", label: "Nobody" },
  { value: "all", label: "Everyone" },
  { value: "enemy", label: "Enemy team only" },
];

const CORE_STAT_MODES: ModeOption[] = [
  { value: "weaponPower", label: "Weapon power" },
  { value: "plating", label: "Plating" },
  { value: "firewall", label: "Firewall" },
];

function emitEnumSwitch(
  base: CompiledShopBase,
  progIndex: number,
  def: ProgramDef,
  v: VisitedNode,
  field: string,
  prefix: string,
  defVal: string,
  options: ModeOption[],
  out: CatalogueStep[],
): void {
  const cur = typeof v.node[field] === "string" ? (v.node[field] as string) : defVal;
  const curLabel = options.find((o) => o.value === cur)?.label ?? cur;
  for (const opt of options) {
    if (opt.value === cur) continue;
    const stepId = `prog:${def.id}:${v.path}:${field}:set:${opt.value}`;
    if (base.onlyId !== undefined && stepId !== base.onlyId) continue;
    const edited = cloneJson(def);
    const target = nodeAtPath(edited, v.path);
    if (!target) continue;
    target[field] = opt.value;
    if (opt.apply) opt.apply(target, v.node.block);
    const step = validateProgramTransform(base, progIndex, edited, {
      id: stepId,
      kind: "mode",
      label: `${prefix}: ${opt.label}`,
      targetId: def.id,
      path: v.path,
      field,
      block: v.node.block,
      before: curLabel,
      after: opt.label,
    });
    if (step) out.push(step);
  }
}

/** Emits mode-switch steps for damage types, % target Integrity, echo sources, and cleanse scope. */
export function stepBlockModes(
  base: CompiledShopBase,
  progIndex: number,
  def: ProgramDef,
  visited: VisitedNode[],
  out: CatalogueStep[],
): void {
  for (const v of visited) {
    const b = v.node.block;
    if (b === "dmg.direct" || b === "dmg.dot" || b === "dmg.echo") {
      emitEnumSwitch(base, progIndex, def, v, "type", "Damage type", "tech", DAMAGE_TYPES, out);
    }
    if (b === "dmg.direct" || b === "dmg.dot") {
      emitEnumSwitch(base, progIndex, def, v, "pctOf", "Target % Integrity", "none", PCT_OF_MODES, out);
    }
    if (b === "dmg.echo") {
      emitEnumSwitch(base, progIndex, def, v, "from", "Echo source", "owner", ECHO_SOURCES, out);
    }
    if (b === "def.cleanse") {
      emitEnumSwitch(base, progIndex, def, v, "scope", "Cleanse scope", "cc", CLEANSE_SCOPES, out);
    }
    if (b === "trg.on_kill") {
      emitEnumSwitch(base, progIndex, def, v, "on", "Trigger event", "takedown", KILL_EVENTS, out);
    }
    if (b === "trg.chance") {
      emitEnumSwitch(base, progIndex, def, v, "on", "Event source", "attack", CHANCE_EVENTS, out);
    }
    if (b === "cnd.target_status") {
      emitEnumSwitch(base, progIndex, def, v, "status", "Status check", "cc", TARGET_STATUSES, out);
    }
    if (b === "cnd.facing") {
      emitEnumSwitch(base, progIndex, def, v, "relation", "Facing", "behind", FACING_MODES, out);
    }
    if (b === "cnd.terrain") {
      emitEnumSwitch(base, progIndex, def, v, "near", "Terrain", "wall", TERRAIN_MODES, out);
    }
    if (b === "vis.disguise") {
      emitEnumSwitch(base, progIndex, def, v, "as", "Disguise as", "melee", DISGUISE_ROLES, out);
    }
    if (b === "mob.dash") {
      emitEnumSwitch(base, progIndex, def, v, "toward", "Dash direction", "aim", DASH_DIRECTIONS, out);
    }
    if (b === "wld.pickup") {
      emitEnumSwitch(base, progIndex, def, v, "who", "Pickup collector", "ally", PICKUP_WHO, out);
    }
    if (b === "wld.wall" || b === "wld.enclosure") {
      emitEnumSwitch(base, progIndex, def, v, "stopsMove", "Stops movement of", "all", STOPS_MODES, out);
      emitEnumSwitch(base, progIndex, def, v, "stopsShots", "Stops projectiles of", "none", STOPS_MODES, out);
    }
    if (b === "frm.stance") {
      emitEnumSwitch(base, progIndex, def, v, "gainStat", "Gain stat", "weaponPower", CORE_STAT_MODES, out);
      emitEnumSwitch(base, progIndex, def, v, "tradeStat", "Trade stat", "plating", CORE_STAT_MODES, out);
    }
    if (b === "st.steal") {
      emitEnumSwitch(base, progIndex, def, v, "stat", "Drained stat", "weaponPower", CORE_STAT_MODES, out);
    }
  }
}
