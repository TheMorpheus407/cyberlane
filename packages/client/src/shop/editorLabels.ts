import { type Blocks, type Category } from "./editorPrimitives.ts";
import { BLOCKS, type BlockSpec } from "@cyberlane/sim";

export const CATEGORY_NAMES: Record<Category, string> = {
  root: "Activation",
  charges: "Charges",
  source: "Recharge source",
  cost: "Cost",
  recast: "Recast",
  stage: "Recast stage",
  hit: "Hit rule",
  trigger: "Trigger",
  delivery: "Delivery",
  effect: "Effect",
  action: "Action",
  condition: "Condition",
};

const VALUE_LABELS: Record<string, string> = {
  enemy: "Enemies",
  ally: "Allies",
  any: "Any",
  operative: "Operatives",
  drone: "Drones",
  neutral: "Neutrals",
  structure: "Structures",
  enemyOperative: "Enemy Operatives",
  enemyDrone: "Enemy Drones",
  ownDrone: "Own Drones (denies)",
  summon: "Summons",
  attack: "Basic attacks",
  program: "Programs",
  tech: "Tech",
  kinetic: "Kinetic",
  override: "Override (ignores defences)",
  none: "None",
  max: "Max Integrity",
  current: "Current Integrity",
  missing: "Missing Integrity",
  caster: "Toward me",
  origin: "Toward where it came from",
  aim: "Toward the aim point",
  target: "Toward the unit",
  away: "Away from the aim point",
  self: "Me",
  add: "Add stacks",
  consume: "Consume all",
  others: "My other Programs",
  all: "All my Programs",
  undamaged: "Undamaged",
  still: "Standing still",
  inCover: "In cover",
  base: "Base",
  weaponPower: "Weapon Power",
  compute: "Compute",
  plating: "Plating",
  firewall: "Firewall",
  fireRate: "Fire Rate",
  regen: "Regeneration",
  basicAttack: "Basic attacks",
  daemon: "Daemons",
  dot: "Damage over time",
};

/** Value labels that depend on the parameter they belong to. */
const VALUE_LABELS_BY_PARAM: Record<string, string> = {
  "on.target": "The unit hit",
  "on.self": "Me",
  "who.target": "The unit hit",
  "who.self": "Mine",
  "scope.self": "This Program",
  "toward.target": "Toward the unit",
  "pctOf.none": "No",
  "group.none": "None",
};

export function humanizeName(name: string): string {
  const spaced = name
    .replace(/_/g, " ")
    .replace(/([a-z0-9])([A-Z])/g, "$1 $2")
    .toLowerCase()
    .trim()
    .replace(/\bhp\b/g, "HP")
    .replace(/\bcc\b/g, "CC")
    .replace(/\baps\b/g, "attacks/s");
  return spaced.charAt(0).toUpperCase() + spaced.slice(1);
}

export function blockName(id: string, blocks: Blocks): string {
  return blocks[id]?.label ?? humanizeName(id.split(".").at(-1) ?? id);
}

export function categoryName(c: string): string {
  return (CATEGORY_NAMES as Record<string, string>)[c] ?? humanizeName(c);
}

export function slotTitle(blockId: string, slot: string): string {
  return BLOCKS[blockId]?.slots[slot]?.label ?? humanizeName(slot);
}

/** True when a slot resolves to a non-empty readable plain-words title. */
export function hasSlotTitle(blockId: string, slot: string): boolean {
  const title = slotTitle(blockId, slot);
  return title.length > 0 && !/[._]/.test(title);
}

export function paramLabel(blockId: string, param: string): string {
  return BLOCKS[blockId]?.params[param]?.label ?? humanizeName(param);
}

/** True when a parameter resolves to a non-empty readable plain-words label. */
export function hasParamLabel(blockId: string, param: string): boolean {
  const label = paramLabel(blockId, param);
  return label.length > 0 && !/[._]/.test(label);
}

export function valueLabel(value: string, param?: string): string {
  if (param !== undefined) {
    const special = VALUE_LABELS_BY_PARAM[`${param}.${value}`];
    if (special) return special;
  }
  return VALUE_LABELS[value] ?? humanizeName(value);
}

/** Unit text next to a number field. Shares are shown as percentages by the editor instead. */
export function unitLabel(unit: string): string {
  if (unit === "degrees") return "°";
  return unit;
}

/** "share" units are shown as a percentage: 0.3 share -> "30%", 0.02 "share per second" -> "2% per second". */
export function readout(value: number, unit: string): string {
  if (unit.startsWith("share")) {
    const pct = Math.round(value * 1000) / 10;
    return `${pct}%${unit.slice(5)}`;
  }
  return unitLabel(unit);
}

const BLOCK_ID = /\b([a-z]{2,4}\.[a-z_]+)\b/g;

/**
 * Text from a spec (summary or doc) for players: remarks about the survey and the spec dropped, `names` and block
 * ids in plain words.
 */
export function plainText(text: string, blockId: string | null, blocks: Blocks): string {
  const spec = blockId ? blocks[blockId] : undefined;
  const sentences = text.split(/(?<=\.)\s+/).filter((s) => !/\bsurvey\b/.test(s) || /\([^()]*survey[^()]*\)/.test(s));
  let out = sentences.join(" ");
  out = out.replace(/\s*\([^()]*\bsurvey\b[^()]*\)/g, "");
  out = out.replace(/\s*\(v\d+ section [^()]*\)/g, "");
  // Parenthetical remarks about ids that are not blocks ("res.health_cost is the Integrity part").
  out = out.replace(/\s*\(([^()]*)\)/g, (all, inner: string) => {
    const ids = inner.match(BLOCK_ID) ?? [];
    return ids.some((id) => !blocks[id]) ? "" : all;
  });
  // `names`: plain lower-case words read well as they are ("up to max units"), the others by their labels.
  out = out.replace(/`([^`]+)`/g, (_all, name: string) => {
    if (spec && spec.slots[name]) return `"${slotTitle(spec.id, name)}"`;
    if (spec && spec.params[name]) return /^[a-z]+$/.test(name) ? name : `"${paramLabel(spec.id, name)}"`;
    const opt = /^(\w+): (\w+)$/.exec(name);
    if (spec && opt && spec.params[opt[1]]) return `"${paramLabel(spec.id, opt[1])}: ${valueLabel(opt[2], opt[1])}"`;
    return name;
  });
  out = out.replace(BLOCK_ID, (id: string) => (blocks[id] ? blockName(id, blocks) : id));
  return out.trim();
}

export function capitalize(s: string): string {
  return s.charAt(0).toUpperCase() + s.slice(1);
}

export function lowerFirst(s: string): string {
  return s.charAt(0).toLowerCase() + s.slice(1);
}

/** Doc line of a slot without the leading "act.charges: " that names the block it takes. */
export function slotDoc(doc: string, blocks: Blocks): string {
  const m = /^[a-z]+\.[a-z_*]+: ([\s\S]+)$/.exec(doc);
  return capitalize(plainText(m ? m[1] : doc, null, blocks));
}

/** Readable order of a block's slots: activation parts first, then the slots in the order of the spec. */
const SLOT_ORDER = ["charges", "sources", "cost", "upkeep", "recast", "stages", "trigger", "hit"];

export function orderedSlots(spec: BlockSpec): string[] {
  const names = Object.keys(spec.slots);
  const rank = (s: string): number => {
    const i = SLOT_ORDER.indexOf(s);
    return i >= 0 ? i : SLOT_ORDER.length + names.indexOf(s);
  };
  return names.slice().sort((a, b) => rank(a) - rank(b));
}
