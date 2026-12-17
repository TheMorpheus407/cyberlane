// What kind of play a build is: read from its Program definitions and from where its Credits go.
//
// The balance target counts "clearly different ways to play" in the stable mixture. Two builds that differ in a
// radius are not two ways to play; a skillshot build and a zone build are. A Program gets its kinds from its
// blocks; a build gets the kinds that carry a real share of what it spends on Programs, and its family is the
// set of those kinds. Search results are grouped by family before they enter a population.
import type { BuildSpec, Step } from "@cyberlane/botclient";
import type { Preview, PriceBreakdown, ProgramDef } from "@cyberlane/sim";

/** Kinds of play, in the order they are listed in reports. */
export const KINDS = ["skillshot", "targeted control", "targeted damage", "on-hit", "zone", "siege", "mobility", "sustain", "few or no Programs"] as const;
export type Kind = (typeof KINDS)[number];

type Node = { block?: string; [key: string]: unknown };

const DODGEABLE = new Set(["del.line", "del.line_area", "del.cone", "del.circle", "del.nova", "del.global", "wld.trap"]);
const HARD_CONTROL = new Set(["cc.stun", "cc.root", "cc.airborne", "cc.pull", "cc.knockback"]);
const DAMAGE = new Set(["dmg.direct", "dmg.dot", "dmg.execute"]);
const MOVES = new Set(["mob.dash", "mob.blink", "mob.leap", "mob.haste"]);
const ATTACK_STATS = new Set(["weaponPower", "attackDamage", "fireRate", "attacksPerSecond"]);

interface Context {
  /** The hostile delivery the walk is inside: "target" (a cast on a unit), "area" (anything that can be left), "attack" (it rides on a basic attack), or null. */
  hostile: "target" | "area" | "attack" | null;
  /** Inside a delivery on the owner or an ally. */
  helpful: boolean;
  structures: boolean;
}

function children(n: Node): Node[] {
  const out: Node[] = [];
  for (const key of Object.keys(n)) {
    const v = n[key];
    if (Array.isArray(v)) {
      for (const item of v) if (item !== null && typeof item === "object" && typeof (item as Node).block === "string") out.push(item as Node);
    } else if (v !== null && typeof v === "object" && typeof (v as Node).block === "string") out.push(v as Node);
  }
  return out;
}

/** True if a Program does nothing but take its owner home (an Uplink). */
export function isUplink(def: ProgramDef): boolean {
  let teleport = false;
  let other = false;
  const walk = (n: Node): void => {
    const b = n.block ?? "";
    if (b === "mob.teleport") teleport = true;
    else if (b.startsWith("dmg.") || b.startsWith("cc.") || b.startsWith("def.") || b.startsWith("del.") || b.startsWith("wld.") || b.startsWith("st.") || MOVES.has(b)) other = true;
    for (const c of children(n)) walk(c);
  };
  walk(def.root as Node);
  return teleport && !other;
}

/** The kinds of play one Program stands for (several are possible; an Uplink has none). */
export function programKinds(def: ProgramDef): Kind[] {
  const found = new Set<Kind>();
  if (isUplink(def)) return [];
  const walk = (n: Node, c: Context): void => {
    const b = n.block ?? "";
    let next = c;
    const side = n.side;
    if (b === "trg.on_attack_hit" || b === "del.attack") {
      // What rides on a basic attack is on-hit, whatever it is: its damage is not a cast on a unit.
      found.add("on-hit");
      next = { hostile: "attack", helpful: false, structures: false };
    } else if (b === "del.target_enemy") {
      next = { hostile: "target", helpful: false, structures: Array.isArray(n.affects) && (n.affects as string[]).includes("structure") };
    } else if (b === "wld.zone") {
      if (side === "ally") next = { hostile: null, helpful: true, structures: false };
      else {
        found.add("zone");
        next = { hostile: "area", helpful: false, structures: Array.isArray(n.affects) && (n.affects as string[]).includes("structure") };
      }
    } else if (DODGEABLE.has(b)) {
      if (side === "ally") next = { hostile: null, helpful: true, structures: false };
      else next = { hostile: "area", helpful: false, structures: Array.isArray(n.affects) && (n.affects as string[]).includes("structure") };
    } else if (b === "del.self" || b === "del.target_ally") {
      next = { hostile: null, helpful: true, structures: false };
    } else if (MOVES.has(b)) {
      found.add("mobility");
    } else if (b === "def.heal" || b === "def.shield") {
      if (c.helpful || c.hostile === null) found.add("sustain");
    } else if (b === "st.buff") {
      const stat = String(n.stat ?? "");
      if (ATTACK_STATS.has(stat)) found.add("on-hit");
      else if (stat === "regen" || stat === "integrityRegen" || stat === "plating" || stat === "firewall" || stat === "integrity" || stat === "maxIntegrity") found.add("sustain");
      else if (stat === "moveSpeed") found.add("mobility");
    } else if (HARD_CONTROL.has(b)) {
      if (c.hostile === "target") found.add("targeted control");
      else if (c.hostile === "area") found.add("skillshot");
    } else if (DAMAGE.has(b)) {
      if (c.hostile === "target") found.add("targeted damage");
      // A zone's damage is the zone's; any other area that deals damage is a skillshot.
      else if (c.hostile === "area") found.add("skillshot");
      if (c.structures) found.add("siege");
    } else if (b === "cc.slow") {
      if (c.hostile === "area") found.add("skillshot");
    }
    for (const kid of children(n)) walk(kid, next);
  };
  walk(def.root as Node, { hostile: null, helpful: false, structures: false });
  // A zone on the ground is a zone; the circle that places it does not make it a skillshot.
  if (found.has("zone") && found.has("skillshot")) {
    let onlyZoneDamage = true;
    const scan = (n: Node, inZone: boolean, inArea: boolean): void => {
      const b = n.block ?? "";
      const zone = inZone || b === "wld.zone";
      const area = inArea || (DODGEABLE.has(b) && n.side !== "ally");
      if ((DAMAGE.has(b) || HARD_CONTROL.has(b) || b === "cc.slow") && area && !zone) onlyZoneDamage = false;
      for (const kid of children(n)) scan(kid, zone, area);
    };
    scan(def.root as Node, false, false);
    if (onlyZoneDamage) found.delete("skillshot");
  }
  // Control cast on a unit with a little damage next to it is control.
  if (found.has("targeted control")) found.delete("targeted damage");
  return KINDS.filter((k) => found.has(k));
}

/** A build's Programs and Augment levels after its opening, as a build request. */
export function openingBuild(opening: Step[]): { augments: Record<string, number>; programs: ProgramDef[] } {
  const augments: Record<string, number> = {};
  const programs: ProgramDef[] = [];
  for (const step of opening) {
    if ("replace" in step) {
      const at = programs.findIndex((p) => p.id === step.replace);
      if (at >= 0) programs.splice(at, 1, step.program);
    } else if ("program" in step) {
      if (!programs.some((p) => p.id === step.program.id)) programs.push(step.program);
    } else if ("remove" in step) {
      const at = programs.findIndex((p) => p.id === step.remove);
      if (at >= 0) programs.splice(at, 1);
    } else if ("augment" in step) augments[step.augment] = (augments[step.augment] ?? 0) + 1;
  }
  return { augments, programs };
}

export interface Family {
  /** The kinds that carry the build, largest share first; "few or no Programs" alone if Programs carry little. */
  kinds: Kind[];
  /** The family's name: its kinds joined with " + ". */
  key: string;
  /** Share of the build's price that its Programs are, at the budget it was read at. */
  programShare: number;
  /** Credits per kind (a Program with two kinds counts for both). */
  credits: Partial<Record<Kind, number>>;
}

/** Share of a build's Program spend a kind needs to be one of the build's kinds. */
const KIND_SHARE = 0.25;
/** Share of the whole price that Programs need before a build counts as a build with Programs. */
const PROGRAM_SHARE = 0.12;

/**
 * The family of a build: what `programs` and `augments` (the build at some budget) spend on which kind of
 * Program. `explain` is the public price function.
 */
export function familyOf(preview: Preview, build: { augments: Record<string, number>; programs: ProgramDef[] }): Family {
  const programs = build.programs.filter((p) => !isUplink(p));
  const r = preview.explain({ augments: build.augments, programs });
  const none: Family = { kinds: ["few or no Programs"], key: "few or no Programs", programShare: 0, credits: {} };
  if ("reason" in r) return none;
  const b = r as PriceBreakdown;
  const credits: Partial<Record<Kind, number>> = {};
  let spent = 0;
  for (const pp of b.programs) {
    const def = programs.find((p) => p.id === pp.id);
    if (!def) continue;
    const c = Math.max(0, pp.credits);
    spent += c;
    for (const k of programKinds(def)) credits[k] = (credits[k] ?? 0) + c;
  }
  const programShare = b.total > 0 ? Math.min(1, spent / b.total) : 0;
  if (programs.length === 0 || programShare < PROGRAM_SHARE) return { ...none, programShare, credits };
  const kinds = KINDS.filter((k) => (credits[k] ?? 0) >= KIND_SHARE * spent).sort((x, y) => (credits[y] ?? 0) - (credits[x] ?? 0) || KINDS.indexOf(x) - KINDS.indexOf(y));
  if (kinds.length === 0) return { ...none, programShare, credits };
  return { kinds, key: kinds.join(" + "), programShare, credits };
}

/** The family of a build spec, read after its whole opening. */
export function familyOfSpec(preview: Preview, spec: BuildSpec): Family {
  return familyOf(preview, openingBuild(spec.opening));
}
