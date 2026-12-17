// Plain-language descriptions of Programs for tooltips, the shop catalog and the build editor: one summary
// sentence, the tree as nested lines, key figures, the damage type, what a cast aims at, and whether the Program
// takes its owner home. Every registered block has one small text template; parameters are read from the
// compiled Program (defaults filled in), numbers keep at most two decimals, and no block id reaches the text.
// Pure: no DOM, so tests and tools use it as the browser does.
import type { Amount, CNode, CompiledProgram, DamageType, ProgramPrice } from "@cyberlane/sim";
import { BODY_SCALE_STATS, emptyAmount } from "@cyberlane/sim";
import { ancestorsOf, carrierOf, programDamageType, selfInflicted } from "./focus.ts";

export interface ProgramDescription {
  name: string;
  kind: "active" | "passive" | "channel" | "toggle";
  /** One plain sentence: what it does, e.g. "Fires a skillshot that deals Tech damage and slows." */
  summary: string;
  /** What happens, nested by depth, generated from the tree. */
  lines: { depth: number; text: string }[];
  /** Key figures for tooltips and the shop catalog (Range, Damage, Charges, Recharge, Cost, Wind-up, ...). */
  facts: { label: string; value: string }[];
  damageType: DamageType | null;
  /** What a cast must supply (from prog.aims[0].kind). */
  aim: "none" | "enemy" | "ally" | "point";
  /** True if the Program takes its owner home (mob.teleport to the base): the client puts it on the Uplink key too. */
  recall: boolean;
}

type Line = { depth: number; text: string };
type Fact = { label: string; value: string };
interface Cost {
  integrity: number;
  bandwidth: number;
  energy: number;
  credits: number;
}

// ---- numbers and words ------------------------------------------------------------------------------------------

/** A number with at most two decimals, trailing zeros dropped. Never "NaN". */
export function fmt(v: number): string {
  if (typeof v !== "number" || !isFinite(v)) return "0";
  const r = Math.round(v * 100) / 100;
  return r === 0 ? "0" : String(r);
}

const pct = (share: number): string => `${fmt(share * 100)}%`;
const sec = (v: number): string => `${fmt(v)} s`;
const metres = (v: number): string => `${fmt(v)} m`;

function num(n: CNode, key: string): number {
  const v = n.p[key];
  return typeof v === "number" && isFinite(v) ? v : 0;
}

function str(n: CNode, key: string): string {
  const v = n.p[key];
  return typeof v === "string" ? v : "";
}

function list(n: CNode, key: string): string[] {
  const v = n.p[key];
  return Array.isArray(v) ? v.filter((x): x is string => typeof x === "string") : [];
}

function given(n: CNode, key: string): boolean {
  return typeof n.p[key] === "number";
}

/** True if the parameter differs from the block's default, so that defaults stay out of the text. */
function nonDefault(n: CNode, key: string): boolean {
  const s = n.spec.params[key];
  return !s || !("def" in s) || n.p[key] !== s.def;
}

function defaultSet(n: CNode, key: string): string[] {
  const s = n.spec.params[key];
  return s && s.kind === "set" && s.def ? s.def : [];
}

function sameSet(a: string[], b: string[]): boolean {
  return a.length === b.length && a.every((x) => b.indexOf(x) >= 0);
}

/** "inCover" -> "in cover", "my_mark" -> "my mark". */
function humanise(key: string): string {
  return key
    .replace(/_/g, " ")
    .replace(/([a-z0-9])([A-Z])/g, "$1 $2")
    .toLowerCase();
}

function word(map: Record<string, string>, key: string): string {
  return map[key] ?? humanise(key);
}

function joinList(items: string[], conj: "and" | "or"): string {
  if (items.length <= 1) return items[0] ?? "";
  return `${items.slice(0, -1).join(", ")} ${conj} ${items[items.length - 1]}`;
}

function cap(s: string): string {
  return s.length > 0 ? s.charAt(0).toUpperCase() + s.slice(1) : s;
}

function lower(s: string): string {
  return s.length > 0 ? s.charAt(0).toLowerCase() + s.slice(1) : s;
}

function plural(k: number, one: string, many: string): string {
  return `${fmt(k)} ${k === 1 ? one : many}`;
}

function ordinal(k: number): string {
  const t = k % 100;
  const tail = t >= 11 && t <= 13 ? "th" : k % 10 === 1 ? "st" : k % 10 === 2 ? "nd" : k % 10 === 3 ? "rd" : "th";
  return `${k}${tail}`;
}

const CAST_ORDINAL = ["", "First", "Second", "Third", "Fourth", "Fifth"];
const TYPE_NAME: Record<string, string> = { tech: "Tech", kinetic: "Kinetic", override: "Override" };
const STAT_NAME: Record<string, string> = {
  weaponPower: "Weapon Power",
  compute: "Compute",
  plating: "Plating",
  firewall: "Firewall",
  fireRate: "Fire Rate",
  regen: "regeneration",
};
const CLASS_PLURAL: Record<string, string> = { operative: "Operatives", drone: "Drones", neutral: "neutrals", structure: "structures" };
const CLASS_ONE: Record<string, string> = { operative: "Operative", drone: "Drone", neutral: "neutral", structure: "structure" };
const RECHARGE_CLASS: Record<string, string> = {
  enemyOperative: "enemy Operatives",
  enemyDrone: "enemy Drones",
  ownDrone: "own Drones",
  neutral: "neutrals",
  summon: "summons",
};
const PCT_OF: Record<string, string> = { max: "max", current: "current", missing: "missing" };
/** Deliveries that carry their children away from the owner: areas below them are not the Program's own area. */
const REACHING = ["del.line", "del.line_area", "del.cone", "del.target_enemy", "del.target_ally", "del.attack", "del.global", "trg.on_attack_hit"];
/** Slots that are parts of the activation or of a shot (facts and heads), not things that happen. */
const HIDDEN_SLOTS = ["charges", "cost", "upkeep", "hit", "sources"];

// ---- amounts ----------------------------------------------------------------------------------------------------

function amountOf(n: CNode, key = "amount"): Amount {
  const a: Amount = emptyAmount();
  const v: unknown = n.p[key];
  if (typeof v === "number" && isFinite(v)) a.flat = v;
  else if (typeof v === "object" && v !== null) {
    const src = v as Record<string, unknown>;
    const out = a as unknown as Record<string, number>;
    for (const k of Object.keys(out)) {
      const x = src[k];
      if (typeof x === "number" && isFinite(x)) out[k] = x;
    }
  }
  return a;
}

function scaling(a: Amount): string[] {
  const out: string[] = [];
  if (a.weaponPower > 0) out.push(`${fmt(a.weaponPower)} x Weapon Power`);
  if (a.compute > 0) out.push(`${fmt(a.compute)} x Compute`);
  if (a.maxIntegrity > 0) out.push(`${pct(a.maxIntegrity)} of max Integrity`);
  if (a.plating > 0) out.push(`${fmt(a.plating)} x Plating`);
  if (a.firewall > 0) out.push(`${fmt(a.firewall)} x Firewall`);
  for (const s of BODY_SCALE_STATS) {
    if (s.classic) continue;
    const v = a[s.key];
    if (v <= 0) continue;
    if (s.dim === "points") out.push(`${pct(v)} of ${s.label}`);
    else out.push(`${fmt(v)} per ${s.unit} ${s.label}`);
  }
  if (a.perStack > 0) out.push(`${fmt(a.perStack)} per stack`);
  if (a.perMetre > 0) out.push(`${fmt(a.perMetre)} per metre travelled`);
  return out;
}

/** "70 (+0.6 x Compute, +0.12 x Weapon Power)"; without a flat part "1.3 x Weapon Power"; nothing at all "0". */
export function amountText(a: Amount): string {
  const parts = scaling(a);
  if (a.flat > 0) return parts.length > 0 ? `${fmt(a.flat)} (+${parts.join(", +")})` : fmt(a.flat);
  return parts.length > 0 ? parts.join(" + ") : "0";
}

function pctPart(n: CNode): string {
  const of = str(n, "pctOf");
  if (of === "" || of === "none" || num(n, "pct") <= 0) return "";
  return `${pct(num(n, "pct"))} of the target's ${word(PCT_OF, of)} Integrity`;
}

/** Damage split into a leading figure and a parenthesised tail; `flat` tells which of the two shapes it has. */
function damageParts(n: CNode): { lead: string; tail: string; flat: boolean } {
  const a = amountOf(n);
  const parts = scaling(a);
  const share = pctPart(n);
  if (share) parts.push(share);
  if (a.flat > 0) return { lead: fmt(a.flat), tail: parts.length > 0 ? ` (+${parts.join(", +")})` : "", flat: true };
  return { lead: parts.length > 0 ? parts.join(" + ") : "0", tail: "", flat: parts.length === 0 };
}

function typeName(n: CNode): string {
  return word(TYPE_NAME, str(n, "type") || "tech");
}

/** The cap of a percentage part against anything but Operatives, or "" without a percentage part. */
function capNote(n: CNode, perSecond: boolean): string {
  if (!pctPart(n)) return "";
  return `at most ${fmt(num(n, "pctCap"))}${perSecond ? " per second" : ""} on non-Operatives`;
}

function damageLine(n: CNode): string {
  const t = typeName(n);
  const d = damageParts(n);
  if (n.block === "dmg.dot") {
    const every = nonDefault(n, "interval") ? `, a pulse every ${sec(num(n, "interval"))}` : "";
    const core = d.flat ? `${d.lead} ${t} damage${d.tail} per second` : `${d.lead} per second as ${t} damage`;
    const limit = capNote(n, true);
    return `${core} for ${sec(num(n, "seconds"))}${every}${limit ? ` (${limit})` : ""}`;
  }
  const limit = capNote(n, false);
  if (d.flat && d.tail && limit) return `${d.lead} ${t} damage${d.tail.slice(0, -1)}, ${limit})`;
  return (d.flat ? `${d.lead} ${t} damage${d.tail}` : `${d.lead} as ${t} damage`) + (limit ? ` (${limit})` : "");
}

function costText(c: Cost): string {
  const parts: string[] = [];
  if (c.bandwidth > 0) parts.push(`${fmt(c.bandwidth)} Bandwidth`);
  if (c.energy > 0) parts.push(`${fmt(c.energy)} Energy`);
  if (c.integrity > 0) parts.push(`${fmt(c.integrity)} Integrity`);
  if (c.credits > 0) parts.push(`${fmt(c.credits)} Credits per use`);
  return parts.join(", ");
}

// ---- context in the tree ----------------------------------------------------------------------------------------

function slotName(n: CNode): string {
  const i = n.slot.indexOf("[");
  return i < 0 ? n.slot : n.slot.slice(0, i);
}

/** In the always-on part of a passive or a toggle (and not inside a zone there): what it gives has no end. */
function held(prog: CompiledProgram, n: CNode): boolean {
  let cur = n;
  while (cur.parent >= 0) {
    const parent = prog.nodes[cur.parent];
    if (parent.block === "wld.zone") return false;
    if (parent.parent < 0) return slotName(cur) === "standing" || slotName(cur) === "while";
    cur = parent;
  }
  return false;
}

/** Nothing carries the node away from the owner: a helpful effect here lands on the owner. */
function onOwner(prog: CompiledProgram, n: CNode): boolean {
  const c = carrierOf(prog, n);
  return !c || c.spec.category === "root" || c.block === "trg.periodic" || c.block === "del.self";
}

/** The node runs at the owner's place: at cast level, on a periodic trigger, or on the owner itself. */
function aroundOwner(prog: CompiledProgram, n: CNode): boolean {
  return n.atCast || onOwner(prog, n);
}

/** A hostile effect the owner puts on itself by choice (a drawback inside del.self). */
function drawback(prog: CompiledProgram, n: CNode): boolean {
  return n.spec.hostile === true && carrierOf(prog, n)?.block === "del.self";
}

function inZone(prog: CompiledProgram, n: CNode): boolean {
  return carrierOf(prog, n)?.block === "wld.zone";
}

function visibleKids(n: CNode): number[] {
  const out: number[] = [];
  for (const slot of Object.keys(n.kids)) if (HIDDEN_SLOTS.indexOf(slot) < 0) out.push(...n.kids[slot]);
  return out;
}

function whoPhrase(n: CNode): string {
  const side = str(n, "side") || "enemy";
  const affects = list(n, "affects");
  if (side === "enemy" && sameSet(affects, defaultSet(n, "affects"))) return "";
  const sideWord = side === "ally" ? "allied" : side === "any" ? "enemy and allied" : "enemy";
  return `affects ${sideWord} ${joinList(affects.map((c) => word(CLASS_PLURAL, c)), "and")}`;
}

function withWho(head: string, n: CNode): string {
  const w = whoPhrase(n);
  return w ? `${head}, ${w}` : head;
}

/** "an enemy", "an enemy Operative", "an ally", "an allied Operative or Drone". */
function unitNoun(n: CNode, side: "enemy" | "allied"): string {
  const affects = list(n, "affects");
  if (sameSet(affects, defaultSet(n, "affects"))) return side === "enemy" ? "an enemy" : "an ally";
  return `an ${side} ${joinList(affects.map((c) => word(CLASS_ONE, c)), "or")}`;
}

function speedNote(n: CNode): string {
  return nonDefault(n, "speed") ? ` at ${fmt(num(n, "speed"))} m/s` : "";
}

function hitText(prog: CompiledProgram, n: CNode): string {
  const k = n.kids.hit ?? [];
  if (k.length === 0) return "";
  const h = prog.nodes[k[0]];
  if (h.block === "hit.pierce") {
    const f = num(h, "falloff");
    return `pierces up to ${plural(num(h, "max"), "unit", "units")}${f < 1 ? ` (-${pct(1 - f)} per unit)` : ""}`;
  }
  if (h.block === "hit.return") {
    const f = num(h, "factor");
    return `returns to you, hitting up to ${plural(num(h, "max"), "unit", "units")} each way${f !== 1 ? ` (x${fmt(f)} on the way back)` : ""}`;
  }
  return "";
}

function conditionText(n: CNode): string {
  if (n.block === "cnd.hp") {
    const bound = given(n, "below") ? `at or below ${pct(num(n, "below"))}` : `at or above ${pct(num(n, "above"))}`;
    return str(n, "who") === "self" ? `you are ${bound} Integrity` : `the target is ${bound} Integrity`;
  }
  const s = sec(num(n, "seconds"));
  const state = str(n, "state");
  if (state === "undamaged") return `you have taken no damage for ${s}`;
  if (state === "still") return `you have stood still for ${s}`;
  if (state === "inCover") return `you have been in cover for ${s}`;
  return `you have been ${humanise(state)} for ${s}`;
}

function attackTriggerText(n: CNode): string {
  const every = num(n, "every");
  const lead = every > 1 ? `Every ${ordinal(every)} basic attack hit` : "Every basic attack hit";
  const affects = list(n, "affects");
  const on = sameSet(affects, defaultSet(n, "affects")) ? "" : ` on ${joinList(affects.map((c) => word(CLASS_PLURAL, c)), "or")}`;
  const chain = given(n, "chain") ? ` (fires again within one chain at most ${plural(num(n, "chain"), "time", "times")})` : "";
  return lead + on + chain;
}

const SOURCE_NAME: Record<string, string> = {
  basicAttack: "basic attacks",
  program: "Programs",
  daemon: "Daemons",
  dot: "damage over time",
  drone: "Drones",
  neutral: "neutrals",
};

function damageTakenTriggerText(n: CNode): string {
  const sources = joinList(list(n, "sources").map((s) => word(SOURCE_NAME, s)), "or");
  return `When hit by ${sources}`;
}

function triggerText(n: CNode): string {
  if (n.block === "trg.periodic") return `Every ${sec(num(n, "seconds"))}`;
  if (n.block === "trg.on_damage_taken") return damageTakenTriggerText(n);
  return attackTriggerText(n);
}

function delayLabel(n: CNode): string {
  const r = num(n, "repeat");
  if (r <= 0) return "Never (set to 0 runs)";
  if (r === 1) return `After ${sec(num(n, "seconds"))}`;
  return `After ${sec(num(n, "seconds"))}, then every ${sec(num(n, "interval"))}, ${fmt(r)} times in total`;
}

// ---- recharge ---------------------------------------------------------------------------------------------------

function rechargeClasses(n: CNode): string {
  return joinList(list(n, "classes").map((c) => word(RECHARGE_CLASS, c)), "or");
}

/** What one recharge source needs per charge: "5 s", "3 hits on enemy Drones", "1 takedown". */
export function sourceText(n: CNode): string {
  const count = num(n, "count");
  switch (n.block) {
    case "rch.time":
      return sec(num(n, "seconds"));
    case "rch.hit": {
      const w = str(n, "with");
      const what = w === "attack" ? "basic attack hit" : w === "program" ? "Program hit" : "hit";
      return `${plural(count, what, what + "s")} on ${rechargeClasses(n)}`;
    }
    case "rch.last_hit":
      return `${plural(count, "killing blow", "killing blows")} on ${rechargeClasses(n)}`;
    case "rch.takedown":
      return plural(count, "takedown", "takedowns");
    case "rch.damage_taken":
      return `${fmt(num(n, "amount"))} damage taken from ${rechargeClasses(n)}`;
    case "rch.distance":
      return `${metres(num(n, "metres"))} walked`;
    case "rch.still":
      return `${sec(num(n, "seconds"))} standing still`;
    case "rch.cover":
      return `${sec(num(n, "seconds"))} in cover`;
    case "rch.catch":
      return plural(count, "catch of the returning shot", "catches of the returning shot");
    default:
      return genericText(n);
  }
}

/** "1 charge, recharges every 5 s", "3 charges, one more after 3 hits on enemy Drones"; "" without charges. */
export function chargesSentence(prog: CompiledProgram): string {
  if (prog.maxCharges <= 0) return "";
  const src = prog.sources.map((s) => (s.block === "rch.time" ? `every ${sourceText(s)}` : `after ${sourceText(s)}`));
  const head = plural(prog.maxCharges, "charge", "charges");
  if (src.length === 0) return head;
  return `${head}, ${prog.maxCharges > 1 ? "one more" : "recharges"} ${joinList(src, "or")}`;
}

/** Text for a block without a template of its own: its name and its numeric parameters with units. */
function genericText(n: CNode): string {
  const bits: string[] = [];
  for (const key of Object.keys(n.spec.params)) {
    const s = n.spec.params[key];
    const v = n.p[key];
    if (s.kind === "number" && typeof v === "number") bits.push(`${fmt(v)}${s.unit ? " " + s.unit : ""}`);
  }
  const name = cap(humanise(n.block.slice(n.block.indexOf(".") + 1)));
  return bits.length > 0 ? `${name}: ${bits.join(", ")}` : name;
}

// ---- lines ------------------------------------------------------------------------------------------------------

interface Group {
  label: string | null;
  kids: number[];
}

interface Part {
  head: string | null;
  groups: Group[];
}

/** The visible slots of a node as groups: first those named in `labels` (in that order), then the rest. */
function slotGroups(n: CNode, labels: Record<string, string | null>): Group[] {
  const order = Object.keys(labels).filter((s) => n.kids[s] !== undefined);
  for (const s of Object.keys(n.kids)) if (order.indexOf(s) < 0 && HIDDEN_SLOTS.indexOf(s) < 0) order.push(s);
  const out: Group[] = [];
  for (const s of order) {
    const kids = n.kids[s];
    if (kids.length > 0) out.push({ label: labels[s] ?? null, kids });
  }
  return out;
}

/** The template of one block: a head line (or none for pure containers) and labelled groups of children. */
function partOf(prog: CompiledProgram, n: CNode): Part {
  const p = (head: string | null, labels: Record<string, string | null> = {}): Part => ({ head, groups: slotGroups(n, labels) });
  const secs = sec(num(n, "seconds"));
  const dist = metres(num(n, "distance"));
  switch (n.block) {
    case "act.active":
      return p(null, { do: null, recast: null });
    case "act.passive":
      return p(null, { standing: "Always on", trigger: null });
    case "act.channel":
      return p(`Channels for ${secs}, standing still${n.p.breaksOnDamage === true ? "; damage breaks it" : ""}`, {
        onStart: "At the start",
        onTick: `Every ${sec(num(n, "interval"))}`,
        onComplete: "When complete",
      });
    case "act.toggle":
      return p(null, { while: "While on" });
    case "act.recast": {
      const stages = n.kids.stages ?? [];
      const window = sec(num(n, "window"));
      const label = (i: number): string => `${CAST_ORDINAL[i + 2] ?? cap(ordinal(i + 2))} cast (within ${window})`;
      return { head: null, groups: stages.map((k, i) => ({ label: label(i), kids: [k] })) };
    }
    case "act.stage":
      return p(null, { do: null });
    case "del.self":
      return p(null, { effects: "On yourself" });
    case "del.target_enemy": {
      const homing = num(n, "speed") > 0 ? `, homing shot at ${fmt(num(n, "speed"))} m/s` : "";
      return p(`Targets ${unitNoun(n, "enemy")} within ${metres(num(n, "range"))}${homing}`, { effects: null });
    }
    case "del.target_ally": {
      const self = n.p.includeSelf !== false;
      const noun = self ? unitNoun(n, "allied") : unitNoun(n, "allied").replace(/^an /, "another ");
      return p(`Targets ${noun} within ${metres(num(n, "range"))}${self ? " (or yourself)" : ""}`, { effects: null });
    }
    case "del.line": {
      const bits = [metres(num(n, "range")), `${metres(num(n, "width"))} wide`, `${fmt(num(n, "speed"))} m/s`];
      const hit = hitText(prog, n);
      if (hit) bits.push(hit);
      const who = whoPhrase(n);
      if (who) bits.push(who);
      return p(`Skillshot line: ${bits.join(", ")}`, { onHit: "On hit", onEnd: "Where it ends" });
    }
    case "del.line_area":
      return p(withWho(`Instant line of ${metres(num(n, "range"))}, ${metres(num(n, "width"))} wide`, n), { effects: null });
    case "del.cone":
      return p(withWho(`Cone of ${metres(num(n, "range"))}, ${fmt(num(n, "angle"))} degrees wide`, n), { effects: null });
    case "del.circle": {
      const nested = n.hasUnit ? "around the unit hit" : "around that point";
      const where = !n.atCast ? nested : num(n, "range") > 0 ? `at a point within ${metres(num(n, "range"))}` : "around you";
      const when = num(n, "delay") > 0 ? `, lands after ${sec(num(n, "delay"))}` : "";
      return p(withWho(`Circle of ${metres(num(n, "radius"))} radius ${where}${when}`, n), { effects: null, atPoint: "At the centre" });
    }
    case "del.nova": {
      const own = aroundOwner(prog, n);
      const where = own ? "around you" : n.hasUnit ? "around the unit hit" : "around that point";
      return p(withWho(`${own ? "Area" : "Burst"} of ${metres(num(n, "radius"))} radius ${where}`, n), { effects: null });
    }
    case "del.attack": {
      const k = num(n, "count");
      const window = sec(num(n, "window"));
      const head = k > 1 ? `Empowers the next ${fmt(k)} basic attacks within ${window}` : `Empowers the next basic attack within ${window}`;
      return p(withWho(head, n), { onHit: "On hit" });
    }
    case "del.delay":
      return p(null, { then: delayLabel(n) });
    case "del.global": {
      const side = str(n, "side");
      const sideWord = side === "ally" ? "allied " : side === "any" ? "" : "enemy ";
      const who = joinList(list(n, "affects").map((c) => word(CLASS_ONE, c)), "and");
      return p(`Reaches every ${sideWord}${who} on the map${n.p.requiresVision === true ? " that your team sees" : ""}`, { effects: null });
    }
    case "del.split": {
      const count = num(n, "count");
      const head = `Splits to up to ${plural(count, "other enemy", "other enemies")} within ${metres(num(n, "spread"))} at ${pct(num(n, "share"))} strength`;
      return p(withWho(head, n), { effects: null });
    }
    case "del.chain": {
      const jumps = num(n, "jumps");
      const fall = num(n, "falloff");
      const fade = fall < 1 ? ` (-${pct(1 - fall)} per jump)` : "";
      const head = `Chains up to ${plural(jumps, "time", "times")} within ${metres(num(n, "jumpRange"))}${fade}`;
      return p(withWho(head, n), { effects: null });
    }
    case "dmg.direct":
    case "dmg.dot":
      return p(damageLine(n));
    case "dmg.execute":
      return p(`Kills the target at or below ${pct(num(n, "threshold"))} of its max Integrity`);
    case "cc.slow":
      return p(`Slow ${pct(num(n, "pct"))}${held(prog, n) ? "" : ` for ${secs}`}`);
    case "cc.stun": {
      const grow = num(n, "perMetre") > 0 ? ` (+${fmt(num(n, "perMetre"))} s per metre travelled, up to ${sec(num(n, "maxSeconds"))})` : "";
      return p(`Stun for ${secs}${grow}`);
    }
    case "cc.root":
      return p(`Root for ${secs}`);
    case "cc.silence":
      return p(`Silence for ${secs}: no Program casts`);
    case "cc.airborne":
      return p(`Knock-up for ${secs}`);
    case "cc.knockback":
      return p(`Knocks back ${dist}${speedNote(n)}`);
    case "cc.pull": {
      const c = carrierOf(prog, n);
      const centre = c !== null && (c.block === "del.circle" || c.block === "del.nova" || c.block === "wld.zone");
      const to = str(n, "to") === "origin" ? (centre ? "toward the centre" : "toward where the hit came from") : "toward you";
      const gap = nonDefault(n, "gap") ? `, stopping ${metres(num(n, "gap"))} short` : "";
      return p(`Pulls up to ${dist} ${to}${speedNote(n)}${gap}`);
    }
    case "def.heal":
      return p(`Heals ${amountText(amountOf(n))}${num(n, "seconds") > 0 ? ` over ${secs}` : ""}`);
    case "def.shield":
      return p(`Shield of ${amountText(amountOf(n))} for ${secs}`);
    case "def.lifesteal": {
      const sources = joinList(list(n, "sources").map((s) => word(SOURCE_NAME, s)), "and");
      return p(`Heals for ${pct(num(n, "pct"))} of damage dealt by ${sources}${held(prog, n) ? "" : ` for ${secs}`}`);
    }
    case "st.buff":
    case "st.debuff": {
      const sign = n.block === "st.buff" ? "+" : "-";
      const stat = str(n, "stat");
      const what = stat === "regen" ? "Integrity regeneration per second" : word(STAT_NAME, stat);
      const base = num(n, "amount");
      const perStack = num(n, "perStack");
      const mag =
        base > 0 && perStack > 0
          ? `${fmt(base)} (+${fmt(perStack)} per stack)`
          : perStack > 0
            ? `${fmt(perStack)} per stack`
            : fmt(base);
      return p(`${sign}${mag} ${what}${held(prog, n) ? "" : ` for ${secs}`}`);
    }
    case "st.vulnerable":
      return p(`Takes ${pct(num(n, "pct"))} more damage for ${secs}`);
    case "vis.reveal":
      return p(`Reveals the unit for ${secs}`);
    case "mob.dash": {
      const toward = str(n, "toward");
      const where = toward === "target" ? "to the target" : toward === "away" ? "away from the aim" : "toward the aim";
      return p(`Dashes up to ${dist} ${where}${speedNote(n)}`);
    }
    case "mob.blink":
      return p(`Blinks up to ${dist} toward the aim, through walls`);
    case "mob.leap":
      return p(`Leaps up to ${dist} toward the aim, over walls${speedNote(n)}`);
    case "mob.haste":
      return p(`+${pct(num(n, "pct"))} movement speed${held(prog, n) ? "" : ` for ${secs}`}`);
    case "mob.teleport":
      return p(str(n, "to") === "base" ? "Teleports you to your base" : `Teleports you to ${humanise(str(n, "to"))}`);
    case "stk.stack": {
      const key = humanise(str(n, "key"));
      const onSelf = str(n, "on") === "self";
      if (str(n, "op") === "consume") {
        const most = nonDefault(n, "max") ? `, at most ${fmt(num(n, "max"))}` : "";
        return p(`Consumes all ${key} stacks${onSelf ? " on you" : ""}${most}`, { onConsume: null });
      }
      const upTo = nonDefault(n, "max") ? `, up to ${fmt(num(n, "max"))}` : "";
      const head = `Adds ${plural(num(n, "add"), `${key} stack`, `${key} stacks`)}${onSelf ? " to you" : ""}${upTo}, lasting ${secs}`;
      return p(head, {
        onAdd: "Per stack",
        onThreshold: given(n, "threshold") ? `At ${fmt(num(n, "threshold"))} stacks (consumed)` : null,
      });
    }
    case "cd.reduce": {
      const scope = str(n, "scope");
      const whose = scope === "others" ? "your other Programs" : scope === "all" ? "all your Programs" : "this Program";
      const s = num(n, "seconds");
      const f = num(n, "fill");
      if (s > 0 && f > 0) return p(`Shortens the recharge of ${whose} by ${sec(s)} and ${pct(f)} of a charge`);
      if (f > 0) return p(`Adds ${pct(f)} of a charge to ${whose}`);
      return p(`Shortens the recharge of ${whose} by ${sec(s)}`);
    }
    case "cnd.hp":
    case "cnd.time_in_state": {
      const cond = conditionText(n);
      return p(null, { then: `If ${cond}`, else: (n.kids.then ?? []).length > 0 ? "Otherwise" : `Unless ${cond}` });
    }
    case "trg.on_attack_hit":
    case "trg.on_damage_taken":
    case "trg.periodic":
      return p(null, { effects: triggerText(n) });
    case "wld.zone": {
      const shape = n.p.follow === true ? `Aura of ${metres(num(n, "radius"))} radius around you` : `Zone of ${metres(num(n, "radius"))} radius`;
      const life = held(prog, n) ? "" : ` for ${secs}`;
      return p(withWho(`${shape}${life}, pulses every ${sec(num(n, "interval"))}`, n), { effects: null });
    }
    case "wld.trap": {
      const bits = [`${metres(num(n, "radius"))} trigger radius`, `arms after ${sec(num(n, "arm"))}`, `lasts ${secs}`];
      bits.push(`up to ${fmt(num(n, "maxActive"))} at once`);
      if (num(n, "revealRange") > 0) bits.push(`hidden from enemies beyond ${metres(num(n, "revealRange"))}`);
      const within = n.atCast ? ` within ${metres(num(n, "range"))}` : "";
      return p(`Places a trap${within}: ${bits.join(", ")}`, { onTrigger: `When ${unitNoun(n, "enemy")} steps on it` });
    }
    default:
      return p(genericText(n));
  }
}

function render(prog: CompiledProgram, idx: number, depth: number, prefix: string | null, out: Line[]): void {
  const part = partOf(prog, prog.nodes[idx]);
  let pending = prefix;
  let inner = depth;
  if (part.head !== null) {
    out.push({ depth, text: pending ? `${pending}: ${part.head}` : part.head });
    pending = null;
    inner = depth + 1;
  }
  for (const g of part.groups) {
    let label = g.label;
    if (pending) {
      // A container without a line of its own hands its label down to its first child: "At the centre, after 1 s".
      label = label ? `${pending}, ${lower(label)}` : pending;
      pending = null;
    }
    if (part.head === null && label && g.kids.length > 1) {
      // Several children of a timer, condition or trigger: the label gets its own line so that all of them sit
      // below it, apart from the siblings of the container.
      out.push({ depth, text: `${label}:` });
      for (const k of g.kids) render(prog, k, depth + 1, null, out);
      continue;
    }
    g.kids.forEach((k, i) => render(prog, k, inner, i === 0 ? label : null, out));
  }
}

// ---- summary ----------------------------------------------------------------------------------------------------

/** "fires a skillshot" -> "fire a skillshot": the base form of the first verb, for "Targets an enemy to ...". */
function baseForm(phrase: string): string {
  const i = phrase.indexOf(" ");
  const verb = i < 0 ? phrase : phrase.slice(0, i);
  const rest = i < 0 ? "" : phrase.slice(i);
  const base = /(ch|sh|ss|x)es$/.test(verb) ? verb.slice(0, -2) : verb.endsWith("s") ? verb.slice(0, -1) : verb;
  return base + rest;
}

function deliveryVerb(prog: CompiledProgram, n: CNode): string {
  switch (n.block) {
    case "del.line": {
      const h = (n.kids.hit ?? []).map((k) => prog.nodes[k].block)[0];
      return h === "hit.pierce" ? "fires a piercing skillshot" : h === "hit.return" ? "fires a returning skillshot" : "fires a skillshot";
    }
    case "del.line_area":
      return "strikes a straight line";
    case "del.cone":
      return "blasts a cone";
    case "del.circle":
      return num(n, "delay") > 0 ? "calls down a delayed strike" : "strikes an area";
    case "del.nova":
      return aroundOwner(prog, n) ? "strikes everything around you" : "explodes";
    case "del.target_enemy":
      return num(n, "speed") > 0 ? "sends a homing shot" : `strikes ${unitNoun(n, "enemy")}`;
    case "del.target_ally":
      return `targets ${unitNoun(n, "allied")}`;
    case "del.attack":
      return num(n, "count") > 1 ? `empowers your next ${fmt(num(n, "count"))} basic attacks` : "empowers your next basic attack";
    case "del.global":
      return "reaches every enemy on the map";
    case "del.split":
      return `splits to up to ${plural(num(n, "count"), "extra enemy", "extra enemies")}`;
    case "del.chain":
      return `chains to up to ${plural(num(n, "jumps"), "extra target", "extra targets")}`;
    default:
      return "";
  }
}

function effectVerb(prog: CompiledProgram, n: CNode): string {
  const self = onOwner(prog, n);
  const stat = word(STAT_NAME, str(n, "stat"));
  switch (n.block) {
    case "dmg.direct":
      return `deals ${typeName(n)} damage`;
    case "dmg.dot":
      return `deals ${typeName(n)} damage over time`;
    case "dmg.execute":
      return `executes targets at or below ${pct(num(n, "threshold"))} Integrity`;
    case "cc.slow":
      return "slows";
    case "cc.stun":
      return "stuns";
    case "cc.root":
      return "roots";
    case "cc.silence":
      return self ? "silences you" : "silences";
    case "cc.airborne":
      return "knocks up";
    case "cc.knockback":
      return "knocks back";
    case "cc.pull":
      return "pulls";
    case "def.heal":
      return (self ? "heals you" : "heals") + (num(n, "seconds") > 0 ? " over time" : "");
    case "def.shield":
      return self ? "grants you a shield" : "grants a shield";
    case "def.lifesteal":
      return "heals you for a share of damage dealt";
    case "st.buff":
      return self ? `raises your ${stat}` : `raises ${stat}`;
    case "st.debuff":
      return `lowers ${stat}`;
    case "st.vulnerable":
      return self ? "makes you take more damage" : "makes the target take more damage";
    case "vis.reveal":
      return "reveals";
    case "mob.haste":
      return self ? "grants you movement speed" : "grants movement speed";
    case "mob.dash": {
      const toward = str(n, "toward");
      return toward === "target" ? "dashes to the target" : toward === "away" ? "dashes away" : "dashes";
    }
    case "mob.blink":
      return "blinks";
    case "mob.leap":
      return "leaps";
    case "mob.teleport":
      return "teleports you to your base";
    case "cd.reduce":
      return str(n, "scope") === "self" ? "shortens its own recharge" : "shortens recharges";
    default:
      return `applies ${humanise(n.block.slice(n.block.indexOf(".") + 1))}`;
  }
}

function collect(prog: CompiledProgram, ids: number[], out: string[]): void {
  for (const k of ids) verbsOf(prog, prog.nodes[k], out);
}

function push(out: string[], phrase: string): void {
  if (phrase && out.indexOf(phrase) < 0) out.push(phrase);
}

/** Joins verb phrases; a hit and damage over time of one type read as one phrase ("deals Tech damage up front and over time"). */
function joinVerbs(verbs: string[], base = false): string {
  const out = verbs.slice();
  for (let i = out.length - 1; i >= 0; i--) {
    const m = /^deals (\w+) damage over time$/.exec(out[i]);
    const j = m ? out.indexOf(`deals ${m[1]} damage`) : -1;
    if (m && j >= 0) {
      out[j] = `deals ${m[1]} damage up front and over time`;
      out.splice(i, 1);
    }
  }
  return joinList(base ? out.map(baseForm) : out, "and");
}

/** Verb phrases (third person) for what a node and its children do, drawbacks left out. */
function verbsOf(prog: CompiledProgram, n: CNode, out: string[]): void {
  if (drawback(prog, n)) return;
  const cat = n.spec.category;
  switch (n.block) {
    case "del.delay":
    case "del.self":
    case "act.stage":
      collect(prog, visibleKids(n), out);
      return;
    case "cnd.hp":
    case "cnd.time_in_state": {
      const yes: string[] = [];
      const no: string[] = [];
      collect(prog, n.kids.then ?? [], yes);
      collect(prog, n.kids.else ?? [], no);
      if (no.length === 0 && yes.length > 0) push(out, `${joinVerbs(yes)} if ${conditionText(n)}`);
      else if (yes.length === 0 && no.length > 0) push(out, `${joinVerbs(no)} unless ${conditionText(n)}`);
      else for (const v of yes.concat(no)) push(out, v);
      return;
    }
    case "stk.stack": {
      const key = humanise(str(n, "key"));
      if (str(n, "op") === "consume") {
        push(out, `consumes ${key} stacks`);
        collect(prog, n.kids.onConsume ?? [], out);
        return;
      }
      const perAdd: string[] = [];
      collect(prog, n.kids.onAdd ?? [], perAdd);
      const inner: string[] = [];
      collect(prog, n.kids.onThreshold ?? [], inner);
      if (given(n, "threshold") && inner.length > 0) push(out, `adds ${key} stacks; at ${fmt(num(n, "threshold"))} stacks it ${joinVerbs(inner)}`);
      else if (perAdd.length > 0) push(out, `adds ${key} stacks and ${joinVerbs(perAdd)}`);
      else push(out, `adds ${key} stacks`);
      return;
    }
    case "wld.zone":
      push(out, n.p.follow === true ? "creates an aura" : "creates a zone");
      collect(prog, visibleKids(n), out);
      return;
    case "wld.trap":
      push(out, "places a trap");
      collect(prog, visibleKids(n), out);
      return;
  }
  if (cat === "delivery") {
    push(out, deliveryVerb(prog, n));
    collect(prog, visibleKids(n), out);
    return;
  }
  if (cat === "effect" || cat === "action") push(out, effectVerb(prog, n));
}

interface Lead {
  text: string;
  join: "that" | "to" | "and";
  kids: number[];
}

/** How a sentence starts when its first block delivers or moves: "Fires a skillshot", "Targets an enemy". */
function leadOf(prog: CompiledProgram, n: CNode): Lead | null {
  const kids = visibleKids(n);
  const lead = (text: string, join: Lead["join"], from = kids): Lead => ({ text, join, kids: from });
  switch (n.block) {
    case "del.line":
      return lead(cap(deliveryVerb(prog, n)), "that");
    case "del.line_area":
      return lead("Strikes a straight line", "that");
    case "del.cone":
      return lead("Blasts a cone", "that");
    case "del.circle": {
      const at = n.kids.atPoint ?? [];
      if ((n.kids.effects ?? []).length === 0 && at.length === 1 && prog.nodes[at[0]].block === "wld.zone") {
        return lead("Creates a zone at a target point", "that", visibleKids(prog.nodes[at[0]]));
      }
      return lead(num(n, "delay") > 0 ? "Calls down a delayed strike" : "Strikes an area", "that");
    }
    case "del.nova":
      return lead("Releases a blast around you", "that");
    case "del.target_enemy":
      return num(n, "speed") > 0 ? lead("Sends a homing shot", "that") : lead(`Targets ${unitNoun(n, "enemy")}`, "to");
    case "del.target_ally":
      return lead(`Targets ${unitNoun(n, "allied")}`, "to");
    case "del.attack":
      return lead(cap(deliveryVerb(prog, n)), "to");
    case "del.global": {
      const side = str(n, "side");
      const sideWord = side === "ally" ? "allied " : side === "any" ? "" : "enemy ";
      return lead(`Reaches every ${sideWord}${joinList(list(n, "affects").map((c) => word(CLASS_ONE, c)), "and")} on the map`, "to");
    }
    case "wld.zone":
      return lead(n.p.follow === true ? "Creates an aura around you" : "Creates a zone around you", "that");
    case "wld.trap":
      return lead("Places a trap", "that");
    case "mob.dash": {
      const toward = str(n, "toward");
      return lead(toward === "target" ? "Dashes to the target" : toward === "away" ? "Dashes away from the aim" : "Dashes toward the aim", "and", []);
    }
    case "mob.blink":
      return lead("Blinks toward the aim", "and", []);
    case "mob.leap":
      return lead("Leaps toward the aim", "and", []);
    case "mob.teleport":
      return lead("Teleports you to your base", "and", []);
    default:
      return null;
  }
}

/** One clause for the blocks of a cast (the `do` of an activation or a stage, the `while` of a toggle). */
function castClause(prog: CompiledProgram, ids: number[]): string {
  let rest = ids.slice();
  let prefix = "";
  // A timer in front only shifts the moment: "After 1 s, fires a skillshot ...".
  while (rest.length > 0 && prog.nodes[rest[0]].block === "del.delay") {
    const d = prog.nodes[rest[0]];
    if (!prefix) prefix = `After ${sec(num(d, "seconds"))}, `;
    rest = visibleKids(d).concat(rest.slice(1));
  }
  if (rest.length === 0) return "Has no effect";
  const first = prog.nodes[rest[0]];
  const lead = leadOf(prog, first);
  const verbs: string[] = [];
  const others: string[] = [];
  collect(prog, lead ? lead.kids : [rest[0]], verbs);
  collect(prog, rest.slice(1), lead ? others : verbs);
  let s: string;
  if (!lead) s = verbs.length > 0 ? cap(joinVerbs(verbs)) : "Has no effect";
  else if (verbs.length === 0) s = lead.text;
  else if (lead.join === "to") s = `${lead.text} to ${joinVerbs(verbs, true)}`;
  else s = `${lead.text} ${lead.join} ${joinVerbs(verbs)}`;
  // Blocks beside the first one are not part of what it delivers: "...; it also grants you movement speed".
  const also = others.filter((v) => verbs.indexOf(v) < 0);
  if (also.length > 0) s += `; it also ${joinVerbs(also)}`;
  return prefix ? prefix + lower(s) : s;
}

function summaryOf(prog: CompiledProgram): string {
  const root = prog.nodes[0];
  const kids = (slot: string): number[] => root.kids[slot] ?? [];
  let s = "";
  if (prog.kind === "passive") {
    const parts: string[] = [];
    if (kids("standing").length > 0) parts.push(`Permanently ${lower(castClause(prog, kids("standing")))}`);
    if (prog.trigger) {
      const verbs: string[] = [];
      collect(prog, visibleKids(prog.trigger), verbs);
      const subject =
        prog.trigger.block === "trg.periodic" || prog.trigger.block === "trg.on_damage_taken"
          ? `${triggerText(prog.trigger)} it`
          : triggerText(prog.trigger);
      if (verbs.length > 0) parts.push(`${subject} ${joinVerbs(verbs)}`);
    }
    s = parts.length > 0 ? cap(parts.map((x, i) => (i === 0 ? x : lower(x))).join("; ")) : "Has no effect of its own";
  } else if (prog.kind === "toggle") {
    s = `While on, ${lower(castClause(prog, kids("while")))}`;
  } else if (prog.kind === "channel") {
    const during: string[] = [];
    const after: string[] = [];
    collect(prog, kids("onStart").concat(kids("onTick")), during);
    collect(prog, kids("onComplete"), after);
    s = `Channels for ${sec(num(root, "seconds"))}`;
    if (during.length > 0) s += ` while it ${joinVerbs(during)}`;
    if (after.length > 0) s += `, then ${joinVerbs(after)}`;
  } else {
    s = castClause(prog, kids("do"));
    if (prog.recast) {
      const stages = prog.recast.kids.stages ?? [];
      const window = sec(num(prog.recast, "window"));
      stages.forEach((k, i) => {
        const word2 = (CAST_ORDINAL[i + 2] ?? ordinal(i + 2)).toLowerCase();
        s += `; a ${word2} cast within ${window} ${lower(castClause(prog, prog.nodes[k].kids.do ?? []))}`;
      });
    }
  }
  return s.endsWith(".") ? s : s + ".";
}

// ---- facts ------------------------------------------------------------------------------------------------------

function damageFact(prog: CompiledProgram, n: CNode): string {
  if (n.block === "dmg.execute") return `Kills at or below ${pct(num(n, "threshold"))} Integrity`;
  const t = typeName(n);
  const d = damageParts(n);
  if (n.block === "dmg.dot") {
    const forTime = ` for ${sec(num(n, "seconds"))}`;
    return d.flat ? `${d.lead} ${t}${d.tail} per second${forTime}` : `${d.lead} per second (${t})${forTime}`;
  }
  const s = d.flat ? `${d.lead} ${t}${d.tail}` : `${d.lead} (${t})`;
  return inZone(prog, n) ? `${s} per pulse` : s;
}

function controlFact(n: CNode): string {
  const secs = sec(num(n, "seconds"));
  switch (n.block) {
    case "cc.slow":
      return `Slow ${pct(num(n, "pct"))} for ${secs}`;
    case "cc.stun":
      return `Stun ${secs}`;
    case "cc.root":
      return `Root ${secs}`;
    case "cc.silence":
      return `Silence ${secs}`;
    case "cc.airborne":
      return `Knock-up ${secs}`;
    case "cc.knockback":
      return `Knockback ${metres(num(n, "distance"))}`;
    case "cc.pull":
      return `Pull ${metres(num(n, "distance"))}`;
    default:
      return genericText(n);
  }
}

function rangeFact(prog: CompiledProgram): string {
  const aim = prog.aims[0];
  if (aim && (aim.kind === "enemy" || aim.kind === "ally") && aim.range > 0) return metres(aim.range);
  for (const n of prog.nodes) if (n.atCast && num(n, "range") > 0) return metres(num(n, "range"));
  if (prog.nodes.some((n) => n.atCast && n.block === "del.global")) return "Global";
  return "";
}

function distinct(items: string[], most: number): string {
  const out: string[] = [];
  for (const x of items) if (x && out.indexOf(x) < 0) out.push(x);
  return out.slice(0, most).join(", ");
}

function factsOf(prog: CompiledProgram): Fact[] {
  const facts: Fact[] = [];
  const add = (label: string, value: string): void => {
    if (value) facts.push({ label, value });
  };
  const nodes = prog.nodes;
  const root = nodes[0];
  const blocks = (ids: string[]): CNode[] => nodes.filter((n) => ids.indexOf(n.block) >= 0);

  add("Range", rangeFact(prog));
  const own = (n: CNode): boolean => !ancestorsOf(prog, n).some((a) => REACHING.indexOf(a.block) >= 0);
  const area = nodes.find((n) => (n.block === "del.circle" || n.block === "del.nova" || n.block === "wld.zone") && own(n));
  add("Radius", area ? metres(num(area, "radius")) : "");
  const move = nodes.find((n) => n.atCast && (n.block === "mob.dash" || n.block === "mob.blink" || n.block === "mob.leap"));
  add("Distance", move ? metres(num(move, "distance")) : "");
  add("Damage", distinct(nodes.filter((n) => n.block.startsWith("dmg.") && !selfInflicted(prog, n)).map((n) => damageFact(prog, n)), 3));
  const healing = (n: CNode): string => {
    const over = num(n, "seconds") > 0 ? ` over ${sec(num(n, "seconds"))}` : "";
    return `${amountText(amountOf(n))}${over}${inZone(prog, n) ? " per pulse" : ""}`;
  };
  add("Healing", distinct(blocks(["def.heal"]).map(healing), 2));
  add("Shield", distinct(blocks(["def.shield"]).map((n) => `${amountText(amountOf(n))} for ${sec(num(n, "seconds"))}`), 2));
  add("Control", distinct(nodes.filter((n) => n.block.startsWith("cc.") && !drawback(prog, n)).map(controlFact), 4));

  let duration = "";
  for (const n of nodes) {
    if ((n.block === "wld.zone" && !held(prog, n)) || n.block === "wld.trap") {
      duration = sec(num(n, "seconds"));
      break;
    }
  }
  if (!duration) {
    const timed = ["st.buff", "st.debuff", "mob.haste"];
    const lasting = nodes.find((n) => timed.indexOf(n.block) >= 0 && !held(prog, n) && !inZone(prog, n));
    if (lasting) duration = sec(num(lasting, "seconds"));
  }
  add("Duration", duration);

  if (prog.trigger) add("Trigger", triggerText(prog.trigger));
  if (prog.castSeconds > 0) add("Wind-up", sec(prog.castSeconds));
  if (prog.kind === "channel") add("Channel", `${sec(num(root, "seconds"))}${root.p.breaksOnDamage === true ? ", broken by damage" : ""}`);
  if (prog.recast) {
    const k = (prog.recast.kids.stages ?? []).length;
    add("Recast", `${plural(k, "more cast", "more casts")} within ${sec(num(prog.recast, "window"))}`);
  }
  if (prog.maxCharges > 1) add("Charges", fmt(prog.maxCharges));
  add("Recharge", prog.sources.map(sourceText).join(" or "));
  add("Cost", costText(prog.cost));
  const upkeep = costText(prog.upkeep);
  add("Upkeep", upkeep ? `${upkeep} per second` : "");
  if (prog.kind === "toggle" && prog.group !== "none") add("Group", humanise(prog.group));
  return facts;
}

// ---- entry point ------------------------------------------------------------------------------------------------

/**
 * Describes a compiled Program. With its price breakdown the damage type follows the most expensive damage block
 * (as the icon tint does); without one it is the type of the first damage block.
 */
export function describeProgram(prog: CompiledProgram, price?: ProgramPrice): ProgramDescription {
  const lines: Line[] = [];
  render(prog, 0, 0, null, lines);
  return {
    name: prog.name,
    kind: prog.kind,
    summary: summaryOf(prog),
    lines,
    facts: factsOf(prog),
    damageType: programDamageType(prog, price),
    aim: prog.aims[0]?.kind ?? "none",
    recall: prog.nodes.some((n) => n.block === "mob.teleport" && n.p.to === "base"),
  };
}
