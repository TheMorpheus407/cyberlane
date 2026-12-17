// Builds as the search sees them: a list of purchases in order (Programs and Augment levels) and the Augment
// cycle that follows. With the Credits of a match that order decides what a player owns when. This file makes
// random builds from the registered blocks, changes them (mutation), combines two of them (crossover) and
// describes them. All randomness comes from a seeded generator, so a search can be repeated exactly.
import type { BuildSpec, Step } from "@cyberlane/botclient";
import { UPLINK } from "@cyberlane/botclient";
import type { BodyScaleKey, Preview, Prng, ProgramDef } from "@cyberlane/sim";
import { BLOCKS, BODY_SCALE_KEYS, BODY_SCALE_MAP, createHasher, scaleCoeffMax } from "@cyberlane/sim";

export interface Genome {
  /** Purchases in order. */
  steps: Step[];
  /** Augments bought in this order, cyclically, once the steps are done. */
  plan: string[];
}

type Node = { block: string; [key: string]: unknown };

const AUGMENTS = [
  "weapon",
  "fireRate",
  "attackRange",
  "projectileSpeed",
  "critChance",
  "lifesteal",
  "kineticPen",
  "techPen",
  "integrity",
  "integrityRegen",
  "plating",
  "firewall",
  "chassis",
  "resilience",
  "healPower",
  "mobility",
  "vision",
  "compute",
  "bandwidth",
  "bandwidthRegen",
  "energy",
  "energyRegen",
  "rechargeHaste",
];
/** Augments a random plan draws from, weighted towards core stats while keeping all 23 Augments reachable. */
const PLAN_POOL = [
  "weapon", "weapon", "weapon",
  "integrity", "integrity", "integrity",
  "fireRate", "fireRate",
  "plating", "plating",
  "compute", "compute", "compute",
  "firewall", "firewall",
  "mobility", "bandwidth",
  "chassis", "chassis",
  "critChance", "critChance",
  "lifesteal", "lifesteal",
  "kineticPen", "techPen",
  "healPower", "rechargeHaste", "rechargeHaste",
  "attackRange", "projectileSpeed", "integrityRegen", "resilience",
  "vision", "bandwidthRegen", "energy", "energyRegen",
];
const MAX_PROGRAMS = 4;

// ---- random helpers -------------------------------------------------------------------------------------------

function pick<T>(rng: Prng, list: T[]): T {
  return list[rng.int(list.length)];
}

function chance(rng: Prng, p: number): boolean {
  return rng.next() < p;
}

/** What a generated Wall or Enclosure stops: mostly the plain wall, and every other legal pair now and then. */
function stops(rng: Prng): { stopsMove: string; stopsShots: string } {
  const stopsMove = pick(rng, ["all", "all", "all", "enemy", "none"]);
  const stopsShots = stopsMove === "none" ? pick(rng, ["all", "enemy"]) : pick(rng, ["none", "none", "all", "enemy"]);
  return { stopsMove, stopsShots };
}

/** A number between lo and hi, rounded to `step`. */
function num(rng: Prng, lo: number, hi: number, step = 0.1): number {
  const v = lo + rng.next() * (hi - lo);
  return Math.round(v / step) * step;
}

/** A number between lo and hi on a logarithmic scale (durations, recharge times). */
function logNum(rng: Prng, lo: number, hi: number, step = 0.5): number {
  const v = lo * Math.exp(rng.next() * Math.log(hi / lo));
  return Math.max(lo, Math.round(v / step) * step);
}

function clean(v: number): number {
  return Math.round(v * 1000) / 1000;
}

// ---- random Programs ------------------------------------------------------------------------------------------

const EXTRA_BODY_STATS: BodyScaleKey[] = BODY_SCALE_KEYS.filter((k) => !BODY_SCALE_MAP[k].classic);

function amount(rng: Prng, lo: number, hi: number): unknown {
  const flat = Math.round(num(rng, lo, hi, 5));
  const r = rng.next();
  if (r < 0.4) return flat;
  if (r < 0.62) return { flat: Math.round(flat * 0.7), compute: clean(num(rng, 0.2, 0.9)) };
  if (r < 0.78) return { flat: Math.round(flat * 0.6), weaponPower: clean(num(rng, 0.3, 1.1)) };
  if (r < 0.86) return { flat: Math.round(flat * 0.6), maxIntegrity: clean(num(rng, 0.03, 0.1, 0.01)) };
  // Sample universal stat scaling across all 18 added body stats (scaled relative to stat reference magnitude).
  const key = pick(rng, EXTRA_BODY_STATS);
  const s = BODY_SCALE_MAP[key];
  const coeff = Math.min(s.amtCap, clean(Math.max(s.dotStep, (num(rng, 0.15, 0.6, 0.05) * Math.max(20, flat)) / Math.max(0.5, s.ref))));
  return { flat: Math.round(flat * 0.65), [key]: coeff };
}

/** Occasionally attaches a valid universal `scale` term onto a valued numeric parameter of `node`. */
function maybeScaleParam(rng: Prng, node: Node, param: string, prob = 0.2): Node {
  if (!chance(rng, prob)) return node;
  const spec = BLOCKS[node.block];
  const ps = spec?.params[param];
  if (!ps || ps.kind !== "number") return node;
  const sk = pick(rng, BODY_SCALE_KEYS as BodyScaleKey[]);
  const maxC = scaleCoeffMax(node.block, param, ps, sk, node);
  const coeff = clean(Math.min(maxC, Math.max(0.001, (ps.max - ps.min) * num(rng, 0.04, 0.18, 0.02) / Math.max(0.5, BODY_SCALE_MAP[sk].ref))));
  if (coeff <= 0 || coeff > maxC) return node;
  const scale = (node.scale as Record<string, Record<string, number>> | undefined) ?? {};
  scale[param] = { ...(scale[param] ?? {}), [sk]: coeff };
  node.scale = scale;
  return node;
}

function damage(rng: Prng, scale: number): Node {
  const type = pick(rng, ["tech", "tech", "kinetic", "override"]);
  const node: Node = { block: "dmg.direct", amount: amount(rng, 30 * scale, 170 * scale), type };
  if (chance(rng, 0.08)) {
    node.pctOf = pick(rng, ["max", "current", "missing"]);
    node.pct = clean(num(rng, 0.03, 0.12, 0.01));
  }
  return node;
}

/** One hostile effect. `scale` shrinks magnitudes for things that apply often (zones, on-hit Daemons). */
function hostileEffect(rng: Prng, scale: number): Node {
  const r = rng.next();
  if (r < 0.34) return damage(rng, scale);
  if (r < 0.43) return maybeScaleParam(rng, { block: "cc.stun", seconds: clean(Math.max(0.2, num(rng, 0.4, 1.8) * Math.min(1, scale * 1.5))) }, "seconds");
  if (r < 0.49) return maybeScaleParam(rng, { block: "cc.root", seconds: clean(Math.max(0.3, num(rng, 0.6, 2.5) * Math.min(1, scale * 1.5))) }, "seconds");
  if (r < 0.57) return maybeScaleParam(rng, { block: "cc.slow", pct: clean(num(rng, 0.2, 0.6, 0.05)), seconds: clean(num(rng, 0.8, 3)) }, chance(rng, 0.5) ? "pct" : "seconds");
  if (r < 0.61) return { block: "cc.knockback", distance: clean(num(rng, 2, 6, 0.5)) };
  if (r < 0.64) return { block: "cc.pull", distance: clean(num(rng, 3, 9, 0.5)) };
  if (r < 0.67) return { block: "cc.airborne", seconds: clean(Math.max(0.2, num(rng, 0.4, 1.2) * Math.min(1, scale * 1.5))) };
  if (r < 0.72) return maybeScaleParam(rng, { block: "dmg.dot", amount: amount(rng, 10 * Math.max(0.5, scale), 35 * Math.max(0.5, scale)), seconds: clean(num(rng, 2, 5, 0.5)) }, "seconds", 0.35);
  if (r < 0.75) return { block: "st.debuff", stat: pick(rng, ["plating", "firewall", "weaponPower", "fireRate"]), amount: 0, seconds: clean(num(rng, 2, 5, 0.5)) };
  if (r < 0.77) return { block: "dmg.execute", threshold: clean(num(rng, 0.08, 0.25, 0.01)) };
  if (r < 0.79) return { block: "vis.reveal", seconds: clean(num(rng, 2, 6, 0.5)) };
  if (r < 0.81) return { block: "cc.silence", seconds: clean(Math.max(0.5, num(rng, 1, 4, 0.5) * Math.min(1, scale * 1.5))) };
  if (r < 0.83) return { block: "st.vulnerable", pct: clean(num(rng, 0.15, 0.5, 0.05)), seconds: clean(num(rng, 2, 5, 0.5)) };
  // Wave 1-8 + interference hostile effects: hard/soft CC, heal cut, stat steal, echo mark, tether, banish, swap, forced attack, copy, neutral commandeer.
  const w = pick(rng, [
    "cc.taunt", "cc.fear", "cc.charm", "cc.blind", "cc.disarm", "cc.sleep", "cc.suppress",
    "cc.ground", "cc.tether", "cc.polymorph", "cc.banish", "cc.forced_attack",
    "st.heal_reduction", "st.steal", "dmg.echo", "mob.swap", "frm.copy", "msc.neutral_interaction",
  ]);
  switch (w) {
    case "cc.taunt":
    case "cc.suppress":
      return { block: w, seconds: clean(num(rng, 0.5, 2, 0.25)) };
    case "cc.forced_attack":
      return { block: "cc.forced_attack", seconds: clean(num(rng, 0.5, 2.5, 0.25)), radius: clean(num(rng, 4, 10, 1)) };
    case "cc.fear":
    case "cc.charm":
    case "cc.polymorph":
      return { block: w, seconds: clean(num(rng, 0.5, 2, 0.25)), slowPct: clean(num(rng, 0.15, 0.5, 0.05)) };
    case "cc.blind":
    case "cc.disarm":
    case "cc.sleep":
    case "cc.ground":
    case "cc.break":
      return { block: w, seconds: clean(num(rng, 1, 3.5, 0.5)) };
    case "cc.tether":
      return { block: "cc.tether", to: "caster", seconds: clean(num(rng, 1, 2.5, 0.5)), breakRange: clean(num(rng, 5, 9, 0.5)), onHold: [{ block: "cc.root", seconds: 1 }] };
    case "cc.banish":
      return { block: "cc.banish", seconds: clean(num(rng, 1, 2.5, 0.5)) };
    case "st.heal_reduction":
      return { block: "st.heal_reduction", pct: clean(num(rng, 0.25, 0.6, 0.05)), seconds: clean(num(rng, 2, 6, 0.5)) };
    case "st.steal":
      return { block: "st.steal", stat: pick(rng, ["weaponPower", "plating", "firewall"]), pct: clean(num(rng, 0.05, 0.2, 0.05)), flat: Math.round(num(rng, 5, 25, 5)), seconds: clean(num(rng, 3, 7, 1)) };
    case "dmg.echo":
      return { block: "dmg.echo", seconds: clean(num(rng, 2, 4, 0.5)), pct: clean(num(rng, 0.15, 0.45, 0.05)), flat: Math.round(num(rng, 20, 80, 10)), type: pick(rng, ["tech", "kinetic", "override"]) };
    case "frm.copy":
      return { block: "frm.copy", budget: Math.round(num(rng, 300, 1800, 150)), seconds: clean(num(rng, 6, 16, 2)) };
    case "msc.neutral_interaction":
      return { block: "msc.neutral_interaction", seconds: clean(num(rng, 4, 12, 2)) };
    default:
      return { block: "mob.swap" };
  }
}

/**
 * What a search looks at in particular: `credits` gives every cast Program a cost in Credits per use,
 * `drawbacks` gives every cast Program one to three self-inflicted drawbacks. Without a focus both appear now
 * and then. Set once before a search; the generator is otherwise a pure function of its seed.
 */
export type Focus = "none" | "credits" | "drawbacks";
let FOCUS: Focus = "none";

export function setFocus(focus: Focus): void {
  FOCUS = focus;
}

/** One drawback the owner inflicts on itself when it casts. */
function drawback(rng: Prng): Node {
  const r = rng.next();
  if (r < 0.22) return { block: "cc.slow", pct: clean(num(rng, 0.3, 0.8, 0.05)), seconds: clean(num(rng, 1, 4, 0.5)) };
  if (r < 0.44) return { block: "cc.root", seconds: clean(num(rng, 0.5, 3, 0.5)) };
  if (r < 0.64) return { block: "cc.silence", seconds: clean(num(rng, 1, 6, 0.5)) };
  if (r < 0.82) return { block: "st.vulnerable", pct: clean(num(rng, 0.2, 0.6, 0.05)), seconds: clean(num(rng, 2, 6, 0.5)) };
  if (r < 0.95) return { block: "vis.reveal", seconds: clean(num(rng, 3, 10, 0.5)) };
  return { block: "cc.stun", seconds: clean(num(rng, 0.3, 1, 0.1)) };
}

/** Adds the cost in Credits and the drawbacks a Program may carry (always, under the matching focus). */
function withExtras(rng: Prng, root: Node): void {
  if (root.block !== "act.active" && root.block !== "act.channel") return;
  if (chance(rng, FOCUS === "credits" ? 1 : 0.06)) {
    const c = (root.cost as Node | undefined) ?? { block: "res.cost" };
    c.credits = Math.round(num(rng, 10, 150, 5)) * (FOCUS === "credits" && chance(rng, 0.25) ? 5 : 1);
    root.cost = c;
  }
  if (chance(rng, FOCUS === "drawbacks" ? 1 : 0.08)) {
    const count = FOCUS === "drawbacks" ? 1 + rng.int(3) : 1;
    const effects: Node[] = [];
    for (let i = 0; i < count; i++) {
      const d = drawback(rng);
      if (!effects.some((e) => e.block === d.block)) effects.push(d);
    }
    const slot = root.block === "act.active" ? "do" : "onStart";
    const list = ((root[slot] as Node[] | undefined) ?? []).filter((n) => n.block !== "del.self");
    list.push({ block: "del.self", effects });
    root[slot] = list;
  }
}

function fixDebuff(rng: Prng, n: Node): Node {
  if (n.block === "st.debuff") n.amount = n.stat === "fireRate" ? clean(num(rng, 0.2, 0.6)) : Math.round(num(rng, 10, 40, 1));
  return n;
}

function hostileEffects(rng: Prng, scale: number): Node[] {
  const count = 1 + (chance(rng, 0.55) ? 1 : 0) + (chance(rng, 0.15) ? 1 : 0);
  const out: Node[] = [];
  const seen: Record<string, boolean> = {};
  for (let i = 0; i < count; i++) {
    const e = fixDebuff(rng, hostileEffect(rng, scale));
    if (seen[e.block]) continue;
    seen[e.block] = true;
    out.push(e);
  }
  return out;
}

function affects(rng: Prng): string[] {
  const r = rng.next();
  if (r < 0.45) return ["operative", "drone", "neutral"];
  if (r < 0.7) return ["operative"];
  if (r < 0.9) return ["operative", "drone", "neutral", "structure"];
  return ["drone", "neutral", "structure"];
}

/** A hostile delivery around the given effects. */
function hostileDelivery(rng: Prng, effects: Node[]): Node {
  const r = rng.next();
  const a = affects(rng);
  if (r < 0.26) {
    const node: Node = { block: "del.target_enemy", range: clean(num(rng, 4, 12, 0.5)), affects: a, effects };
    if (chance(rng, 0.15)) node.speed = Math.round(num(rng, 14, 40, 1));
    return node;
  }
  if (r < 0.52) {
    const node: Node = { block: "del.line", range: clean(num(rng, 8, 20, 0.5)), width: clean(num(rng, 0.6, 2.6)), speed: Math.round(num(rng, 12, 45, 1)), affects: a, onHit: effects };
    const h = rng.next();
    if (h < 0.24) node.hit = { block: "hit.pierce", max: 2 + rng.int(6), falloff: clean(num(rng, 0.6, 1, 0.05)) };
    else if (h < 0.3) node.hit = { block: "hit.return", max: 1 + rng.int(4), factor: clean(num(rng, 0.4, 1, 0.1)) };
    else if (h < 0.36) node.hit = { block: "hit.bounce", bounces: 1 + rng.int(3), bounceRange: clean(num(rng, 3, 7, 0.5)), falloff: clean(num(rng, 0.6, 0.95, 0.05)) };
    else if (h < 0.42) {
      node.hit = { block: "hit.stick", delay: clean(num(rng, 0.5, 2.5, 0.5)) };
      node.onEnd = [{ block: "del.nova", radius: 2.5, effects: [{ block: "dmg.direct", amount: Math.round(num(rng, 30, 90, 5)) }] }];
    }
    return node;
  }
  if (r < 0.62) return { block: "del.circle", range: clean(num(rng, 6, 14, 0.5)), radius: clean(num(rng, 1.5, 4.5)), delay: chance(rng, 0.3) ? 0 : clean(num(rng, 0.2, 1)), affects: a, effects };
  if (r < 0.71) return { block: "del.nova", radius: clean(num(rng, 2.5, 6.5, 0.5)), affects: a, effects };
  if (r < 0.78) return { block: "del.cone", range: clean(num(rng, 4, 9, 0.5)), angle: 10 * (3 + rng.int(10)), affects: a, effects };
  if (r < 0.84) return { block: "del.line_area", range: clean(num(rng, 5, 12, 0.5)), width: clean(num(rng, 1, 4, 0.5)), affects: a, effects };
  if (r < 0.89) return { block: "del.attack", count: 1 + rng.int(3), window: 5, onHit: effects };
  if (r < 0.92) return { block: "cc.time_stop", range: clean(num(rng, 5, 11, 0.5)), radius: clean(num(rng, 2.5, 4.5, 0.5)), seconds: clean(num(rng, 1.5, 3, 0.5)), alliesFrozen: false };
  if (r < 0.95) return { block: "wld.turret", range: clean(num(rng, 4, 9, 0.5)), attackRange: clean(num(rng, 5, 9, 0.5)), integrity: Math.round(num(rng, 160, 400, 20)), amount: amount(rng, 18, 55), aps: clean(num(rng, 0.8, 1.6, 0.2)), seconds: clean(num(rng, 8, 20, 2)), maxActive: 1 + rng.int(2) };
  if (r < 0.97) return { block: "wld.wall", range: clean(num(rng, 5, 11, 0.5)), width: clean(num(rng, 3, 6, 0.5)), seconds: clean(num(rng, 2, 5, 0.5)), integrity: Math.round(num(rng, 200, 500, 50)), ...stops(rng) };
  if (r < 0.985) return { block: "wld.enclosure", range: clean(num(rng, 4, 10, 0.5)), radius: clean(num(rng, 2.5, 4.5, 0.5)), seconds: clean(num(rng, 2, 4, 0.5)), integrity: Math.round(num(rng, 200, 500, 50)), ...stops(rng) };
  return { block: "del.circle", range: clean(num(rng, 6, 12, 0.5)), radius: clean(num(rng, 1.5, 3)), affects: a, atPoint: [{ block: "wld.trap", range: 0, radius: clean(num(rng, 1, 2.5, 0.5)), revealRange: chance(rng, 0.5) ? 3 : 0, affects: ["operative"], onTrigger: effects }] };
}

function zone(rng: Prng): Node {
  const interval = pick(rng, [0.5, 0.5, 1]);
  const z: Node = { block: "wld.zone", radius: clean(num(rng, 2, 5, 0.5)), seconds: clean(num(rng, 2, 6, 0.5)), interval, affects: affects(rng), effects: [] };
  const effects: Node[] = [{ block: "dmg.direct", amount: amount(rng, 6, 30) }];
  if (chance(rng, 0.5)) effects.push({ block: "cc.slow", pct: clean(num(rng, 0.2, 0.5, 0.05)), seconds: clean(interval + 0.25) });
  else if (chance(rng, 0.15)) effects.push({ block: "cc.root", seconds: 0.3 });
  z.effects = effects;
  if (chance(rng, 0.2)) {
    z.follow = true;
    return z;
  }
  return { block: "del.circle", range: clean(num(rng, 7, 13, 0.5)), radius: z.radius, delay: chance(rng, 0.5) ? 0 : clean(num(rng, 0.2, 0.8)), affects: z.affects, atPoint: [z] };
}

/** Something helpful on the owner (includes Wave 1-8 defences, visibility, summons, mobility, stances, boosts). */
function helpful(rng: Prng): Node {
  const r = rng.next();
  if (r < 0.18) return { block: "def.shield", amount: chance(rng, 0.5) ? Math.round(num(rng, 60, 260, 5)) : { flat: Math.round(num(rng, 40, 140, 5)), maxIntegrity: clean(num(rng, 0.05, 0.15, 0.01)) }, seconds: clean(num(rng, 2, 5, 0.5)) };
  if (r < 0.32) return { block: "def.heal", amount: chance(rng, 0.5) ? Math.round(num(rng, 60, 260, 5)) : { flat: Math.round(num(rng, 40, 140, 5)), maxIntegrity: clean(num(rng, 0.05, 0.15, 0.01)) }, seconds: chance(rng, 0.5) ? 0 : clean(num(rng, 2, 5, 0.5)) };
  if (r < 0.44) {
    const stat = pick(rng, ["weaponPower", "fireRate", "fireRate", "plating", "firewall", "regen"]);
    const amountOf = stat === "fireRate" ? clean(num(rng, 0.2, 0.9)) : stat === "regen" ? Math.round(num(rng, 5, 25, 1)) : Math.round(num(rng, 10, 50, 1));
    return { block: "st.buff", stat, amount: amountOf, seconds: clean(num(rng, 3, 8, 0.5)) };
  }
  if (r < 0.51) return { block: "mob.haste", pct: clean(num(rng, 0.2, 0.7, 0.05)), seconds: clean(num(rng, 2, 5, 0.5)) };
  if (r < 0.58) return { block: "mob.dash", distance: clean(num(rng, 4, 10, 0.5)), speed: Math.round(num(rng, 25, 45, 1)), toward: chance(rng, 0.8) ? "aim" : "away" };
  if (r < 0.62) return { block: "mob.blink", distance: clean(num(rng, 4, 9, 0.5)) };
  if (r < 0.66) return { block: "mob.leap", distance: clean(num(rng, 4, 9, 0.5)) };
  const w = pick(rng, [
    "def.damage_reduction", "def.invulnerable", "def.stasis", "def.untargetable", "def.health_floor",
    "def.spell_shield", "def.cleanse", "def.evasion", "def.projectile_block", "def.revive", "def.rewind", "def.lifesteal",
    "vis.stealth", "vis.camouflage", "vis.true_sight", "vis.disguise", "vis.remote_view",
    "wld.pet", "wld.clone", "wld.decoy", "wld.smoke", "wld.pickup", "ter.brush",
    "mob.grapple", "mob.return", "mob.terrain_pass", "mob.portal",
    "frm.stance", "st.boost", "cd.reset",
  ]);
  switch (w) {
    case "def.damage_reduction":
      return { block: "def.damage_reduction", pct: clean(num(rng, 0.15, 0.55, 0.05)), flat: Math.round(num(rng, 0, 50, 10)), seconds: clean(num(rng, 2, 6, 0.5)) };
    case "def.invulnerable":
      return { block: "def.invulnerable", seconds: clean(num(rng, 0.5, 1.5, 0.25)) };
    case "def.stasis":
      return { block: "def.stasis", seconds: clean(num(rng, 1, 2.5, 0.5)) };
    case "def.untargetable":
      return { block: "def.untargetable", seconds: clean(num(rng, 0.5, 1.5, 0.25)) };
    case "def.health_floor":
      return { block: "def.health_floor", minPct: clean(num(rng, 0.05, 0.2, 0.05)), seconds: clean(num(rng, 1.5, 4, 0.5)) };
    case "def.spell_shield":
      return { block: "def.spell_shield", charges: 1 + rng.int(2), seconds: clean(num(rng, 2, 6, 1)) };
    case "def.cleanse":
      return { block: "def.cleanse", scope: pick(rng, ["cc", "all"]), immuneSeconds: clean(num(rng, 0, 1.5, 0.5)) };
    case "def.evasion":
      return { block: "def.evasion", seconds: clean(num(rng, 1, 3, 0.5)), hits: 1 + rng.int(4) };
    case "def.projectile_block":
      return { block: "def.projectile_block", range: clean(num(rng, 2, 6, 1)), radius: clean(num(rng, 2, 4, 0.5)), seconds: clean(num(rng, 1.5, 4, 0.5)), integrity: Math.round(num(rng, 200, 600, 100)), follow: false };
    case "def.revive":
      return { block: "def.revive", seconds: clean(num(rng, 4, 8, 1)), delay: 2, hpPct: clean(num(rng, 0.35, 0.65, 0.05)) };
    case "def.rewind":
      return { block: "def.rewind", seconds: clean(num(rng, 1.5, 4, 0.5)), keepHigherHp: chance(rng, 0.5) };
    case "def.lifesteal":
      return { block: "def.lifesteal", pct: clean(num(rng, 0.1, 0.35, 0.05)), sources: ["basicAttack", "program"], seconds: clean(num(rng, 3, 8, 1)) };
    case "vis.stealth":
      return { block: "vis.stealth", seconds: clean(num(rng, 1, 2.5, 0.5)) };
    case "vis.camouflage":
      return { block: "vis.camouflage", seconds: clean(num(rng, 4, 10, 2)), detectRadius: clean(num(rng, 4, 8, 1)) };
    case "vis.true_sight":
      return { block: "vis.true_sight", radius: clean(num(rng, 6, 14, 2)), seconds: clean(num(rng, 3, 8, 1)) };
    case "vis.disguise":
      return { block: "vis.disguise", as: pick(rng, ["melee", "ranged", "siege"]), seconds: clean(num(rng, 4, 10, 2)) };
    case "vis.remote_view":
      return { block: "vis.remote_view", range: clean(num(rng, 6, 14, 2)), vision: clean(num(rng, 6, 12, 2)), seconds: clean(num(rng, 10, 24, 4)), integrity: 150, maxActive: 2 };
    case "wld.pet":
      return { block: "wld.pet", integrity: Math.round(num(rng, 200, 500, 50)), moveSpeed: clean(num(rng, 4, 6, 0.5)), attackRange: clean(num(rng, 2, 5, 0.5)), amount: amount(rng, 15, 45), aps: clean(num(rng, 0.8, 1.4, 0.2)), seconds: clean(num(rng, 8, 16, 2)), maxActive: 1 };
    case "wld.clone":
      return { block: "wld.clone", damageShare: clean(num(rng, 0.2, 0.5, 0.05)), damageTakenMul: 2, integrity: Math.round(num(rng, 250, 600, 50)), seconds: clean(num(rng, 5, 12, 1)) };
    case "wld.decoy":
      return { block: "wld.decoy", distance: clean(num(rng, 4, 10, 1)), seconds: clean(num(rng, 3, 7, 1)), integrity: Math.round(num(rng, 150, 400, 50)) };
    case "wld.smoke":
      return { block: "wld.smoke", range: clean(num(rng, 4, 10, 1)), radius: clean(num(rng, 2.5, 4.5, 0.5)), seconds: clean(num(rng, 3, 6, 1)) };
    case "wld.pickup":
      return { block: "wld.pickup", range: clean(num(rng, 2, 8, 1)), radius: 1.5, seconds: 10, who: "ally", onPickup: [{ block: "def.heal", amount: Math.round(num(rng, 60, 160, 10)), seconds: 0 }] };
    case "ter.brush":
      return { block: "ter.brush", range: clean(num(rng, 4, 10, 1)), radius: clean(num(rng, 2, 3.5, 0.5)), seconds: 20, maxActive: 2 };
    case "mob.grapple":
      return { block: "mob.grapple", range: clean(num(rng, 6, 12, 1)), width: 0.7, speed: 30, pullSpeed: 28, terrain: true, onHit: [{ block: "dmg.direct", amount: Math.round(num(rng, 30, 80, 10)) }] };
    case "mob.return":
      return { block: "mob.return", seconds: clean(num(rng, 2, 5, 0.5)), auto: false };
    case "mob.terrain_pass":
      return { block: "mob.terrain_pass", seconds: clean(num(rng, 2, 5, 1)) };
    case "mob.portal":
      return { block: "mob.portal", range: clean(num(rng, 6, 12, 1)), radius: 1.5, seconds: 8, twoWay: true, bothTeams: false };
    case "frm.stance": {
      const stats = ["weaponPower", "plating", "firewall"];
      const gainStat = pick(rng, stats);
      const tradeStat = pick(rng, stats.filter((s) => s !== gainStat));
      return { block: "frm.stance", gainStat, gainAmount: Math.round(num(rng, 20, 60, 10)), tradeStat, tradeAmount: Math.round(num(rng, 10, 40, 10)), seconds: clean(num(rng, 4, 10, 1)) };
    }
    case "st.boost":
      return { block: "st.boost", stat: pick(rng, ["resourceRegen", "recharge"]), amount: clean(num(rng, 0.2, 0.8, 0.1)), seconds: clean(num(rng, 4, 10, 1)) };
    default:
      return { block: "cd.reset", charges: 1 };
  }
}

function source(rng: Prng): Node {
  const r = rng.next();
  if (r < 0.3) return { block: "rch.hit", count: 2 + rng.int(7), classes: chance(rng, 0.5) ? ["enemyOperative"] : ["enemyOperative", "enemyDrone"], with: pick(rng, ["any", "attack", "any"]) };
  if (r < 0.52) return { block: "rch.last_hit", count: 1 + rng.int(4), classes: ["enemyDrone"] };
  if (r < 0.7) return { block: "rch.distance", metres: Math.round(num(rng, 30, 160, 5)) };
  if (r < 0.84) return { block: "rch.damage_taken", amount: Math.round(num(rng, 100, 500, 10)), classes: chance(rng, 0.5) ? ["enemyOperative"] : ["enemyOperative", "enemyDrone"] };
  if (r < 0.92) return { block: "rch.takedown", count: 1 };
  return { block: "rch.still", seconds: clean(num(rng, 3, 15, 0.5)) };
}

function charges(rng: Prng): Node {
  const max = pick(rng, [1, 1, 1, 1, 2, 2, 3]);
  const time: Node = { block: "rch.time", seconds: logNum(rng, 4, 50) };
  const r = rng.next();
  if (r < 0.62) return { block: "act.charges", max, sources: [time] };
  if (r < 0.85) return { block: "act.charges", max, sources: [source(rng)] };
  return { block: "act.charges", max, sources: [{ block: "rch.time", seconds: logNum(rng, 15, 90) }, source(rng)] };
}

function cost(rng: Prng): Node | null {
  const r = rng.next();
  if (r < 0.3) return null;
  if (r < 0.78) return { block: "res.cost", bandwidth: Math.round(num(rng, 15, 75, 5)) };
  if (r < 0.96) return { block: "res.cost", energy: Math.round(num(rng, 15, 60, 5)) };
  return { block: "res.cost", integrity: Math.round(num(rng, 20, 80, 5)) };
}

function activeRoot(rng: Prng, children: Node[]): Node {
  const root: Node = { block: "act.active", charges: charges(rng), do: children };
  const c = cost(rng);
  if (c) root.cost = c;
  if (chance(rng, 0.3)) root.castTime = clean(num(rng, 0.1, 0.7));
  return root;
}

function conditionWrap(rng: Prng, effect: Node): Node {
  const c = pick(rng, ["cnd.hp", "cnd.target_status", "cnd.facing", "cnd.isolation", "cnd.line_of_sight", "cnd.distance", "cnd.terrain"]);
  const fallback: Node = { block: "dmg.direct", amount: 30 };
  switch (c) {
    case "cnd.hp":
      return { block: "cnd.hp", below: clean(num(rng, 0.25, 0.5, 0.05)), then: [effect], else: [fallback] };
    case "cnd.target_status":
      return { block: "cnd.target_status", status: pick(rng, ["cc", "slow", "dot", "any_debuff"]), then: [effect], else: [fallback] };
    case "cnd.facing":
      return { block: "cnd.facing", relation: pick(rng, ["behind", "front", "facing_caster"]), then: [effect], else: [fallback] };
    case "cnd.isolation":
      return { block: "cnd.isolation", radius: clean(num(rng, 3, 7, 0.5)), then: [effect], else: [fallback] };
    case "cnd.line_of_sight":
      return { block: "cnd.line_of_sight", from: "caster", then: [effect], else: [fallback] };
    case "cnd.distance":
      return { block: "cnd.distance", from: "caster", above: clean(num(rng, 4, 8, 0.5)), then: [effect], else: [fallback] };
    default:
      return { block: "cnd.terrain", who: "target", near: pick(rng, ["wall", "cover"]), radius: 1.5, then: [effect], else: [fallback] };
  }
}

/** One random Program of the kinds the generic tactic can play. */
export function randomProgram(rng: Prng, id: string): ProgramDef {
  const r = rng.next();
  let root: Node;
  let proc = 0;
  if (r < 0.44) {
    // A strike: a hostile delivery with effects; now and then wrapped in a condition or paired with a self part.
    let effects = hostileEffects(rng, 1);
    if (chance(rng, 0.14) && effects[0].block === "dmg.direct") effects = [conditionWrap(rng, effects[0]), ...effects.slice(1)];
    const children: Node[] = [hostileDelivery(rng, effects)];
    const extra = rng.next();
    if (extra < 0.08) children.push(helpful(rng));
    else if (extra < 0.12) children.push({ block: "del.self", effects: [{ block: "cc.slow", pct: clean(num(rng, 0.2, 0.5, 0.05)), seconds: clean(num(rng, 1, 2.5, 0.5)) }] });
    else if (extra < 0.15) children.push({ block: "cd.reduce", scope: "others", seconds: Math.round(num(rng, 1, 5, 1)) });
    root = activeRoot(rng, children);
    if (chance(rng, 0.3)) proc = pick(rng, [0.25, 0.5, 1]);
  } else if (r < 0.64) {
    const children: Node[] = [helpful(rng)];
    if (chance(rng, 0.2)) children.push(helpful(rng));
    root = activeRoot(rng, children.filter((c, i) => children.findIndex((o) => o.block === c.block) === i));
    delete root.castTime;
  } else if (r < 0.8) {
    // A triggered Daemon: on-attack-hit (including split/chain) or Wave 1-8 triggers.
    const tKind = rng.next();
    if (tKind < 0.52) {
      const every = pick(rng, [1, 1, 2, 3, 3, 4]);
      const eff: Node[] = [];
      const k = rng.next();
      if (k < 0.38) eff.push({ block: "dmg.direct", amount: amount(rng, 6 * every, 22 * every), type: pick(rng, ["tech", "kinetic", "override"]) });
      else if (k < 0.5) eff.push({ block: "dmg.direct", type: "override", pctOf: "max", pct: clean(num(rng, 0.01, 0.025, 0.005) * every) });
      else if (k < 0.62) eff.push({ block: "cc.slow", pct: clean(num(rng, 0.15, 0.4, 0.05)), seconds: clean(num(rng, 0.8, 2)) });
      else if (k < 0.72) eff.push({ block: "dmg.dot", amount: Math.round(num(rng, 8, 25, 1)), seconds: clean(num(rng, 2, 4, 0.5)) });
      else if (k < 0.82) eff.push({ block: "del.split", count: 1 + rng.int(2), spread: clean(num(rng, 3, 7, 0.5)), share: clean(num(rng, 0.3, 0.6, 0.05)), speed: 30, effects: [{ block: "dmg.direct", amount: Math.round(num(rng, 8, 24, 2)) }] });
      else if (k < 0.91) eff.push({ block: "del.chain", jumps: 2 + rng.int(3), jumpRange: clean(num(rng, 4, 8, 0.5)), falloff: 0.85, effects: [{ block: "dmg.direct", amount: Math.round(num(rng, 20, 60, 5)) }] });
      else eff.push({ block: "stk.stack", key: "mark", add: 1, threshold: 3 + rng.int(3), seconds: 5, onThreshold: [chance(rng, 0.5) ? { block: "dmg.direct", amount: Math.round(num(rng, 60, 160, 5)) } : { block: "cc.stun", seconds: clean(num(rng, 0.5, 1.2)) }] });
      const trigger: Node = { block: "trg.on_attack_hit", every, affects: chance(rng, 0.25) ? ["operative", "drone", "neutral", "structure"] : chance(rng, 0.4) ? ["operative"] : ["operative", "drone", "neutral"], effects: eff };
      root = { block: "act.passive", trigger };
    } else if (tKind < 0.62) {
      root = { block: "act.passive", trigger: { block: "trg.periodic", seconds: clean(num(rng, 4, 14, 1)), effects: [{ block: "del.self", effects: [{ block: "st.buff", stat: pick(rng, ["weaponPower", "plating", "firewall"]), amount: Math.round(num(rng, 15, 60, 5)), seconds: clean(num(rng, 3, 10, 1)) }] }] } };
    } else if (tKind < 0.7) {
      root = { block: "act.passive", trigger: { block: "trg.on_cast", every: 1 + rng.int(2), effects: [{ block: "del.self", effects: [{ block: "def.shield", amount: Math.round(num(rng, 40, 120, 10)), seconds: 2.5 }] }] } };
    } else if (tKind < 0.77) {
      root = { block: "act.passive", trigger: { block: "trg.on_program_hit", every: 1 + rng.int(2), effects: [{ block: "dmg.direct", amount: Math.round(num(rng, 15, 50, 5)) }] } };
    } else if (tKind < 0.84) {
      root = { block: "act.passive", trigger: { block: "trg.on_damage_taken", sources: ["basicAttack", "program"], effects: [{ block: "dmg.direct", amount: Math.round(num(rng, 10, 40, 5)) }] } };
    } else if (tKind < 0.9) {
      root = { block: "act.passive", trigger: { block: "trg.on_kill", on: pick(rng, ["kill", "takedown", "last_hit"]), at: "self", effects: [{ block: "del.self", effects: [{ block: "def.heal", amount: Math.round(num(rng, 40, 140, 10)), seconds: 0 }] }] } };
    } else if (tKind < 0.94) {
      root = { block: "act.passive", trigger: { block: "trg.on_death", effects: [{ block: "del.nova", radius: 4, effects: [{ block: "dmg.direct", amount: Math.round(num(rng, 80, 220, 10)) }] }] } };
    } else if (tKind < 0.97) {
      root = { block: "act.passive", charges: { block: "act.charges", max: 1, sources: [{ block: "rch.time", seconds: 25 }] }, trigger: { block: "trg.low_health", below: 0.3, effects: [{ block: "del.self", effects: [{ block: "def.shield", amount: Math.round(num(rng, 120, 300, 10)), seconds: 4 }] }] } };
    } else {
      root = { block: "act.passive", trigger: { block: "trg.chance", on: pick(rng, ["attack", "program_hit"]), pct: clean(num(rng, 0.15, 0.4, 0.05)), effects: [{ block: "dmg.direct", amount: Math.round(num(rng, 25, 75, 5)) }] } };
    }
  } else if (r < 0.86) {
    // Always on: a stat, lifesteal, or an aura.
    const sk = rng.next();
    if (sk < 0.45) {
      const stat = pick(rng, ["weaponPower", "fireRate", "plating", "firewall", "regen"]);
      const amountOf = stat === "fireRate" ? clean(num(rng, 0.1, 0.4)) : stat === "regen" ? Math.round(num(rng, 2, 10, 1)) : Math.round(num(rng, 8, 40, 1));
      root = { block: "act.passive", standing: [{ block: "st.buff", stat, amount: amountOf }] };
    } else if (sk < 0.65) {
      root = { block: "act.passive", standing: [{ block: "del.self", effects: [{ block: "def.lifesteal", pct: clean(num(rng, 0.08, 0.25, 0.02)), sources: ["basicAttack", "program"] }] }] };
    } else {
      root = { block: "act.passive", standing: [{ block: "wld.zone", radius: clean(num(rng, 2.5, 5, 0.5)), interval: 1, follow: true, affects: affects(rng), effects: [{ block: "dmg.direct", amount: Math.round(num(rng, 4, 16, 1)) }] }] };
    }
  } else if (r < 0.94) {
    root = activeRoot(rng, [zone(rng)]);
  } else if (r < 0.97) {
    // A channel that strikes on every tick.
    root = { block: "act.channel", seconds: clean(num(rng, 1.5, 3, 0.5)), interval: 0.5, charges: charges(rng), onTick: [hostileDelivery(rng, [damage(rng, 0.4)])] };
    const c = cost(rng);
    if (c) root.cost = c;
  } else {
    // A toggle: an aura or a stat while it is on, for an upkeep.
    const inner: Node = chance(rng, 0.5)
      ? { block: "wld.zone", radius: clean(num(rng, 2.5, 5, 0.5)), interval: 1, follow: true, effects: [{ block: "dmg.direct", amount: Math.round(num(rng, 8, 25, 1)) }] }
      : { block: "st.buff", stat: pick(rng, ["weaponPower", "fireRate", "plating"]), amount: chance(rng, 0.5) ? 0.4 : 25 };
    if (inner.block === "st.buff") inner.amount = inner.stat === "fireRate" ? clean(num(rng, 0.2, 0.6)) : Math.round(num(rng, 15, 45, 1));
    root = { block: "act.toggle", charges: { block: "act.charges", max: 1, sources: [{ block: "rch.time", seconds: 4 }] }, upkeep: { block: "res.cost", energy: Math.round(num(rng, 4, 12, 1)) }, while: [inner] };
  }
  withExtras(rng, root);
  // Generated true sight is a short recon window. Keep every time source slower than that window.
  const sight = (root.do as Node[] | undefined)?.find((node) => node.block === "vis.true_sight");
  if (sight && root.charges) {
    for (const source of (root.charges as Node).sources as Node[]) {
      if (source.block === "rch.time") source.seconds = Math.max(Number(source.seconds), Number(sight.seconds) + 1);
    }
  }
  const def: ProgramDef = { id, root };
  if (proc > 0) def.proc = proc;
  return def;
}

// ---- genomes --------------------------------------------------------------------------------------------------

function clone<T>(v: T): T {
  return JSON.parse(JSON.stringify(v)) as T;
}

export function programsOf(g: Genome): ProgramDef[] {
  const out: ProgramDef[] = [];
  for (const s of g.steps) if ("program" in s) out.push(s.program);
  return out;
}

/** Gives the Programs their ids in purchase order (p1, p2, ...; the Uplink keeps its own) and names them. */
function renumber(g: Genome): Genome {
  let n = 0;
  let uplink = false;
  const steps: Step[] = [];
  for (const s of g.steps) {
    if (!("program" in s)) {
      steps.push(s);
      continue;
    }
    if (s.program.id === "uplink") {
      if (!uplink) steps.push(s);
      uplink = true;
      continue;
    }
    if (n >= MAX_PROGRAMS) continue;
    n++;
    const def: ProgramDef = { ...s.program, id: `p${n}` };
    def.name = describeProgram(def).slice(0, 48);
    steps.push({ program: def });
  }
  return { steps, plan: g.plan.slice() };
}

function randomPlan(rng: Prng): string[] {
  const n = 4 + rng.int(3);
  const plan: string[] = [];
  for (let i = 0; i < n; i++) plan.push(pick(rng, PLAN_POOL));
  return plan;
}

export function randomGenome(rng: Prng): Genome {
  const count = pick(rng, [1, 2, 2, 2, 3, 3, 4]);
  const steps: Step[] = [];
  for (let i = 0; i < count; i++) {
    steps.push({ program: randomProgram(rng, `p${i + 1}`) });
    if (i === 0 && chance(rng, 0.7)) steps.push({ program: clone(UPLINK) });
    const augments = rng.int(3);
    for (let k = 0; k < augments; k++) steps.push({ augment: pick(rng, PLAN_POOL) });
  }
  return renumber({ steps, plan: randomPlan(rng) });
}

/** A build without Programs: the control group of a search. */
export function augmentGenome(plan: string[]): Genome {
  return { steps: [], plan: plan.slice() };
}

/** True if every prefix of the purchase order is a legal build (the bot buys them one after another). */
export function isLegal(g: Genome, preview: Preview): boolean {
  const build = { augments: {} as Record<string, number>, programs: [] as ProgramDef[] };
  for (const s of g.steps) {
    if ("program" in s) {
      if (!preview.validate(s.program).program) return false;
      build.programs.push(s.program);
    } else if ("augment" in s) {
      if (AUGMENTS.indexOf(s.augment) < 0) return false;
      build.augments[s.augment] = (build.augments[s.augment] ?? 0) + 1;
    } else if ("step" in s) {
      const next = preview.findStep(build, s.step);
      if (!next) return false;
      build.augments = next.build.augments ?? {};
      build.programs = (next.build.programs ?? []) as ProgramDef[];
    } else if ("remove" in s) {
      build.programs = build.programs.filter((p) => p.id !== s.remove);
    }
  }
  if (g.plan.length === 0 || g.plan.some((a) => AUGMENTS.indexOf(a) < 0)) return false;
  return preview.price(build) >= 0;
}

/** Draws random genomes until one is legal. */
export function randomLegalGenome(rng: Prng, preview: Preview): Genome {
  for (let i = 0; i < 200; i++) {
    const g = randomGenome(rng);
    if (isLegal(g, preview)) return g;
  }
  return augmentGenome(["weapon", "integrity", "weapon", "fireRate", "plating"]);
}

// ---- mutation -------------------------------------------------------------------------------------------------

interface NumberSite {
  holder: Record<string, unknown>;
  key: string;
  min: number;
  max: number;
  integer: boolean;
}

/** Every number in a definition that a mutation may change, with the domain its block gives it. */
function numberSites(node: unknown, out: NumberSite[]): void {
  if (Array.isArray(node)) {
    for (const k of node) numberSites(k, out);
    return;
  }
  if (node === null || typeof node !== "object") return;
  const n = node as Node;
  const spec = typeof n.block === "string" ? BLOCKS[n.block] : undefined;
  for (const key of Object.keys(n)) {
    const v = n[key];
    const p = spec ? spec.params[key] : undefined;
    if (p && p.kind === "number" && typeof v === "number") out.push({ holder: n, key, min: p.min, max: p.max, integer: p.integer === true });
    else if (p && p.kind === "amount") {
      if (typeof v === "number") out.push({ holder: n, key, min: 1, max: p.max, integer: true });
      else if (v !== null && typeof v === "object") {
        const a = v as Record<string, unknown>;
        for (const part of Object.keys(a)) if (typeof a[part] === "number") out.push({ holder: a, key: part, min: part === "flat" ? 0 : 0.01, max: part === "flat" ? p.max : 3, integer: part === "flat" });
      }
    } else if (v !== null && typeof v === "object") numberSites(v, out);
  }
}

/** Lists of hostile effects inside a definition (what a delivery, a zone or a trigger applies). */
function effectLists(node: unknown, out: Node[][]): void {
  if (Array.isArray(node)) {
    for (const k of node) effectLists(k, out);
    return;
  }
  if (node === null || typeof node !== "object") return;
  const n = node as Node;
  const hostileHolder = typeof n.block === "string" && (n.block.startsWith("del.") || n.block === "wld.zone" || n.block === "trg.on_attack_hit" || n.block === "wld.trap") && n.block !== "del.self" && n.block !== "del.target_ally" && n.side !== "ally";
  for (const key of Object.keys(n)) {
    const v = n[key];
    if (hostileHolder && (key === "effects" || key === "onHit" || key === "onTrigger") && Array.isArray(v)) out.push(v as Node[]);
    if (v !== null && typeof v === "object") effectLists(v, out);
  }
}

function jitter(rng: Prng, def: ProgramDef): void {
  const sites: NumberSite[] = [];
  numberSites(def.root, sites);
  if (sites.length === 0) return;
  const changes = 1 + rng.int(2);
  for (let i = 0; i < changes; i++) {
    const s = pick(rng, sites);
    const old = s.holder[s.key] as number;
    // A factor between about 0.6 and 1.6, the same chance up as down.
    const f = Math.exp((rng.next() - 0.5) * 1.0);
    let v = old === 0 ? s.min : old * f;
    v = Math.max(s.min, Math.min(s.max, v));
    s.holder[s.key] = s.integer ? Math.max(Math.ceil(s.min), Math.round(v)) : clean(Math.round(v * 20) / 20);
  }
}

/** One random change to a genome. The result may be illegal; `mutate` checks. */
function change(rng: Prng, g: Genome): Genome {
  const steps = clone(g.steps);
  let plan = g.plan.slice();
  const progIdx = steps.map((s, i) => ("program" in s && s.program.id !== "uplink" ? i : -1)).filter((i) => i >= 0);
  const r = rng.next();
  if (r < 0.34 && progIdx.length > 0) {
    jitter(rng, (steps[pick(rng, progIdx)] as { program: ProgramDef }).program);
  } else if (r < 0.46 && progIdx.length > 0) {
    // Add, remove or replace one hostile effect.
    const def = (steps[pick(rng, progIdx)] as { program: ProgramDef }).program;
    const lists: Node[][] = [];
    effectLists(def.root, lists);
    if (lists.length > 0) {
      const list = pick(rng, lists);
      const k = rng.next();
      const fresh = fixDebuff(rng, hostileEffect(rng, 0.8));
      if (k < 0.4 && list.length < 4 && !list.some((e) => e.block === fresh.block)) list.push(fresh);
      else if (k < 0.7 && list.length > 1) list.splice(rng.int(list.length), 1);
      else list[rng.int(list.length)] = fresh;
    }
  } else if (r < 0.54 && progIdx.length > 0) {
    // A new recharge or a new cost for a Program that is cast.
    const def = (steps[pick(rng, progIdx)] as { program: ProgramDef }).program;
    const root = def.root as Node;
    if (root.block === "act.active" || root.block === "act.channel") {
      if (chance(rng, 0.6)) root.charges = charges(rng);
      else {
        const c = cost(rng);
        if (c) root.cost = c;
        else delete root.cost;
      }
    }
  } else if (r < 0.64 && progIdx.length > 0) {
    const at = pick(rng, progIdx);
    steps[at] = { program: randomProgram(rng, "new") };
  } else if (r < 0.72 && progIdx.length < MAX_PROGRAMS) {
    steps.splice(rng.int(steps.length + 1), 0, { program: randomProgram(rng, "new") });
  } else if (r < 0.78 && progIdx.length > 1) {
    steps.splice(pick(rng, progIdx), 1);
  } else if (r < 0.86 && steps.length > 1) {
    const a = rng.int(steps.length);
    const b = rng.int(steps.length);
    const t = steps[a];
    steps[a] = steps[b];
    steps[b] = t;
  } else if (r < 0.93) {
    const k = rng.next();
    const augIdx = steps.map((s, i) => ("augment" in s ? i : -1)).filter((i) => i >= 0);
    if (k < 0.5 || augIdx.length === 0) steps.splice(rng.int(steps.length + 1), 0, { augment: pick(rng, PLAN_POOL) });
    else if (k < 0.75) steps.splice(pick(rng, augIdx), 1);
    else steps[pick(rng, augIdx)] = { augment: pick(rng, PLAN_POOL) };
  } else if (r < 0.97) {
    plan[rng.int(plan.length)] = pick(rng, PLAN_POOL);
  } else {
    const has = steps.findIndex((s) => "program" in s && s.program.id === "uplink");
    if (has >= 0) steps.splice(has, 1);
    else steps.splice(Math.min(steps.length, 1), 0, { program: clone(UPLINK) });
    plan = plan.slice();
  }
  return renumber({ steps, plan });
}

/** A changed copy of a genome that is a legal build; the genome itself if no legal change is found. */
export function mutate(rng: Prng, g: Genome, preview: Preview): Genome {
  for (let i = 0; i < 30; i++) {
    let next = change(rng, g);
    if (chance(rng, 0.3)) next = change(rng, next);
    if (isLegal(next, preview) && genomeKey(next) !== genomeKey(g)) return next;
  }
  return g;
}

/** A child of two genomes: the purchase order of the first up to a point, then that of the second. */
export function crossover(rng: Prng, a: Genome, b: Genome, preview: Preview): Genome {
  for (let i = 0; i < 20; i++) {
    const cutA = rng.int(a.steps.length + 1);
    const cutB = rng.int(b.steps.length + 1);
    const steps = clone(a.steps.slice(0, cutA)).concat(clone(b.steps.slice(cutB)));
    const child = renumber({ steps, plan: chance(rng, 0.5) ? a.plan : b.plan });
    if (isLegal(child, preview) && programsOf(child).length > 0) return child;
  }
  return a;
}

// ---- reading genomes ------------------------------------------------------------------------------------------

/** Fingerprint of a genome: equal purchases in equal order give an equal key. */
export function genomeKey(g: Genome): string {
  const h = createHasher();
  h.str(JSON.stringify(g.steps.map((s) => ("program" in s ? { proc: s.program.proc ?? 0, root: s.program.root } : "augment" in s ? s.augment : "step" in s ? s.step : s.remove))));
  h.str(g.plan.join(","));
  return h.digest();
}

const SHOWN = ["range", "radius", "width", "speed", "delay", "seconds", "pct", "distance", "amount", "threshold", "count", "max", "every", "stat", "castTime", "metres", "bandwidth", "energy", "integrity", "credits", "angle", "interval", "type"];

function showValue(v: unknown): string {
  if (typeof v === "number") return String(clean(v));
  if (typeof v === "string") return v;
  if (v !== null && typeof v === "object") {
    const a = v as Record<string, number>;
    return Object.keys(a)
      .filter((k) => a[k] !== 0)
      .map((k) => (k === "flat" ? String(a[k]) : `${a[k]}${k === "compute" ? "C" : k === "weaponPower" ? "W" : k === "maxIntegrity" ? "I" : k}`))
      .join("+");
  }
  return "";
}

function describeNode(node: unknown): string {
  if (Array.isArray(node)) return node.map(describeNode).join(", ");
  if (node === null || typeof node !== "object") return "";
  const n = node as Node;
  const params: string[] = [];
  const kids: string[] = [];
  for (const key of Object.keys(n)) {
    if (key === "block") continue;
    const v = n[key];
    if (Array.isArray(v) && v.length > 0 && typeof v[0] === "object") kids.push(describeNode(v));
    else if (v !== null && typeof v === "object" && typeof (v as Node).block === "string") kids.push(describeNode(v));
    else if (SHOWN.indexOf(key) >= 0) params.push(`${key} ${showValue(v)}`);
    else if (key === "affects" && Array.isArray(v)) params.push((v as string[]).map((c) => c[0]).join(""));
    else if (key === "classes" && Array.isArray(v)) params.push((v as string[]).join("/"));
  }
  const head = n.block + (params.length > 0 ? `(${params.join(", ")})` : "");
  return kids.length > 0 ? `${head}[${kids.join("; ")}]` : head;
}

/** A Program as one line: its blocks with the parameters that matter. */
export function describeProgram(def: ProgramDef): string {
  const root = def.root as Node;
  const parts: string[] = [];
  for (const key of Object.keys(root)) {
    if (key === "block" || key === "charges" || key === "cost") continue;
    const v = root[key];
    if (v !== null && typeof v === "object") parts.push(describeNode(v));
    else if (key === "castTime" && v !== 0) parts.push(`wind-up ${String(v)}`);
  }
  const ch = root.charges as Node | undefined;
  let recharge = "";
  if (ch) {
    const src = (ch.sources as Node[]).map((s) => describeNode(s).replace("rch.", "")).join(" + ");
    recharge = ` | ${ch.max !== undefined && ch.max !== 1 ? `${String(ch.max)}x ` : ""}${src}`;
  }
  const c = root.cost as Node | undefined;
  const costText = c ? ` | ${describeNode(c).replace("res.cost", "cost")}` : "";
  const kind = root.block === "act.active" ? "" : root.block.replace("act.", "") + ": ";
  return `${kind}${parts.join("; ")}${recharge}${costText}${def.proc ? ` | proc ${def.proc}` : ""}`;
}

/** A genome as text: its purchases in order, then the cycle. */
export function describeGenome(g: Genome): string {
  const lines: string[] = [];
  let run: string[] = [];
  const flush = (): void => {
    if (run.length > 0) lines.push(`  augments: ${run.join(", ")}`);
    run = [];
  };
  for (const s of g.steps) {
    if ("augment" in s) run.push(s.augment);
    else if ("program" in s) {
      flush();
      lines.push(`  ${s.program.id}: ${s.program.id === "uplink" ? "Uplink" : describeProgram(s.program)}`);
    } else if ("step" in s) {
      flush();
      lines.push(`  step: ${s.step}`);
    } else {
      flush();
      lines.push(`  remove: ${s.remove}`);
    }
  }
  flush();
  lines.push(`  then: ${g.plan.join(", ")}, repeating`);
  return lines.join("\n");
}

/** Ids of all blocks a genome uses. */
export function blocksOf(g: Genome): string[] {
  const seen: Record<string, boolean> = {};
  const walk = (node: unknown): void => {
    if (Array.isArray(node)) {
      for (const k of node) walk(k);
      return;
    }
    if (node === null || typeof node !== "object") return;
    const n = node as Node;
    if (typeof n.block === "string") seen[n.block] = true;
    for (const key of Object.keys(n)) if (n[key] !== null && typeof n[key] === "object") walk(n[key]);
  };
  for (const p of programsOf(g)) if (p.id !== "uplink") walk(p.root);
  return Object.keys(seen).sort();
}

/** The genome as a build a bot can play: generic tactic, dodging on (prices assume a perfect opponent). */
export function toBuildSpec(g: Genome, name: string): BuildSpec {
  const uplink = g.steps.some((s) => "program" in s && s.program.id === "uplink");
  return { name, idea: "found by the league's search", opening: clone(g.steps), kit: [], plans: [g.plan.slice()], dodge: true, uplink: uplink ? "uplink" : null };
}

/** The purchase order of a registered build as a genome (its first Augment plan as the cycle). */
export function fromBuildSpec(spec: BuildSpec): Genome {
  return { steps: clone(spec.opening), plan: spec.plans[0].slice() };
}

/**
 * What a genome owns once `budget` Credits have been spent on it in order: the build, and its price. This is the
 * build "at a given Credit curve"; reports read price terms from it.
 */
export function buildAt(g: Genome, budget: number, preview: Preview): { augments: Record<string, number>; programs: ProgramDef[]; price: number } {
  const build = { augments: {} as Record<string, number>, programs: [] as ProgramDef[] };
  let price = 0;
  const tryStep = (s: Step): "ok" | "illegal" | "dear" => {
    const next = { augments: { ...build.augments }, programs: build.programs.slice() };
    if ("program" in s) next.programs.push(s.program);
    else if ("augment" in s) next.augments[s.augment] = (next.augments[s.augment] ?? 0) + 1;
    else if ("step" in s) {
      const found = preview.findStep(next, s.step);
      if (!found) return "illegal";
      next.augments = found.build.augments ?? {};
      next.programs = (found.build.programs ?? []) as ProgramDef[];
    } else if ("remove" in s) {
      next.programs = next.programs.filter((p) => p.id !== s.remove);
    }
    const p = preview.price(next);
    if (p < 0) return "illegal";
    if (p > budget) return "dear";
    build.augments = next.augments;
    build.programs = next.programs;
    price = p;
    return "ok";
  };
  for (const s of g.steps) if (tryStep(s) !== "ok") return { ...build, price };
  // The cycle, as the bot's shop walks it: the next Augment of the plan that is not at its highest level.
  for (let i = 0; i < 200; i++) {
    let total = 0;
    for (const id of Object.keys(build.augments)) total += build.augments[id];
    let result: "ok" | "illegal" | "dear" = "illegal";
    for (let k = 0; k < g.plan.length && result === "illegal"; k++) result = tryStep({ augment: g.plan[(total + k) % g.plan.length] });
    if (result !== "ok") break;
  }
  return { ...build, price };
}
