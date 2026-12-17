// Reads a Program definition the way a player reads it before using it: what a cast must name, how far and in
// what shape it reaches, and what it does (damage, control, protection, movement). The generic tactic
// (tactic.ts) decides from this alone, so that a bot can play any legal build, not only hand-written ones.
//
// The input is the compiled form of a public definition (`Preview.validate`): the same data every client has.
import type { Amount, BodyScaleKey, CNode, CompiledProgram } from "@cyberlane/sim";
import { BODY_SCALE_KEYS, evalScaledParam } from "@cyberlane/sim";

/** Shape of the delivery that decides where a cast has to be aimed. */
export type Shape = "none" | "target" | "line" | "lineArea" | "cone" | "circle" | "nova" | "attack" | "global" | "trap";

export interface Play {
  id: string;
  kind: "active" | "passive" | "channel" | "toggle";
  /** What a cast command must name, and the range and classes of a unit-targeted cast. */
  aim: "none" | "enemy" | "ally" | "point";
  castRange: number;
  castClasses: string[];
  groundMobility: boolean;
  windup: number;
  /** Seconds the owner stands still for a channel; 0 otherwise. */
  channel: number;
  bandwidth: number;
  energy: number;
  integrity: number;
  /** Credits one use costs. */
  credits: number;
  maxCharges: number;
  /** The delivery that carries the hostile part: its shape and geometry in metres, seconds and metres per second. */
  shape: Shape;
  /** Largest distance from the owner at which the hostile part can touch a unit. */
  reach: number;
  radius: number;
  width: number;
  speed: number;
  /** Seconds between the end of the wind-up and the hit of a ground circle. */
  delay: number;
  /** Classes the hostile part touches. */
  affects: string[];
  /** Touches several units at once (areas, piercing shots, zones). */
  multi: boolean;
  /** Rough damage to one unit per use, with the owner's stats at the time of reading. */
  damage: number;
  /** Seconds of control on the unit hit: cannot act (stun, knock-up), cannot walk (root), and slow as share x seconds. */
  stun: number;
  root: number;
  slow: number;
  /** Metres the unit is pushed away or pulled in. */
  push: number;
  pull: number;
  /** Other hostile riders without a number of their own here (debuff, reveal, stacks). */
  rider: boolean;
  /** The damage needs the target at or below this share of its Integrity (execute, cnd.hp below); 0 = no condition. */
  needsLow: number;
  /** Helpful part on the owner or an ally. */
  heal: number;
  shield: number;
  /** A timed bonus to attacks (Weapon Power, Fire Rate, empowered attacks) or other stats. */
  attackBuff: boolean;
  statBuff: boolean;
  haste: boolean;
  /** Helpful effects can be put on an ally. */
  ally: boolean;
  /** Movement of the owner: where it goes and how far. Blinks ignore roots and walls. */
  move: "none" | "aim" | "target" | "away";
  moveDistance: number;
  blink: boolean;
  /** Takes the owner to its base. */
  teleport: boolean;
  /** Commandeers or bribes a neutral camp monster. */
  neutralControl: boolean;
  /** Has a hostile part at all. */
  hostile: boolean;
}

export interface OwnerStats {
  weaponPower: number;
  compute: number;
  maxIntegrity: number;
  fireRate?: number;
  attackRange?: number;
  projectileSpeed?: number;
  critChance?: number;
  lifesteal?: number;
  kineticPen?: number;
  techPen?: number;
  regen?: number;
  plating?: number;
  firewall?: number;
  radius?: number;
  resilience?: number;
  healPower?: number;
  moveSpeed?: number;
  visionRange?: number;
  bandwidth?: number;
  bandwidthRegen?: number;
  energy?: number;
  energyRegen?: number;
  rechargeHaste?: number;
}

/** Integrity of the target a percentage is read against when a bot estimates damage. */
const REF_TARGET = 800;

function readOwnerStat(s: OwnerStats, key: BodyScaleKey): number {
  const v = s[key];
  return typeof v === "number" ? v : 0;
}

function amountOf(a: Amount | number | undefined, s: OwnerStats): number {
  if (a === undefined) return 0;
  if (typeof a === "number") return a;
  let total = a.flat + a.perStack * 2 + a.perMetre * 8;
  for (let i = 0; i < BODY_SCALE_KEYS.length; i++) {
    const k = BODY_SCALE_KEYS[i];
    const c = a[k];
    if (c > 0) total += c * readOwnerStat(s, k);
  }
  return total;
}

function resolvedParams(n: CNode, s: OwnerStats): Record<string, unknown> {
  if (!n.scales) return n.p;
  const out: Record<string, unknown> = { ...n.p };
  for (const key of Object.keys(n.scales)) {
    const ps = n.spec.params[key];
    if (!ps || ps.kind !== "number") continue;
    out[key] = evalScaledParam(n.block, key, ps, n.p, n.scales[key], (k) => readOwnerStat(s, k));
  }
  return out;
}

const HOSTILE_DELIVERIES: Record<string, Shape> = {
  "del.target_enemy": "target",
  "del.line": "line",
  "del.line_area": "lineArea",
  "del.cone": "cone",
  "del.circle": "circle",
  "del.nova": "nova",
  "del.attack": "attack",
  "del.global": "global",
  "wld.trap": "trap",
};

/** What one compiled Program is for, in the terms the tactic decides by. */
export function analyse(prog: CompiledProgram, stats: OwnerStats): Play {
  const aim = prog.aims[0];
  const root = prog.nodes[0];
  let castRange = aim.range;
  if (aim.rangeNodes && aim.rangeNodes.length > 0) {
    let minRange = Infinity;
    for (const idx of aim.rangeNodes) {
      const rn = prog.nodes[idx];
      const rp = resolvedParams(rn, stats);
      if (typeof rp.range === "number" && rp.range < minRange) minRange = rp.range;
    }
    if (minRange < Infinity) castRange = minRange;
  }
  const p: Play = {
    id: prog.id,
    kind: prog.kind,
    aim: aim.kind,
    castRange,
    castClasses: aim.classes.slice(),
    groundMobility: aim.groundMobility,
    windup: prog.castSeconds,
    channel: prog.kind === "channel" ? (root.p.seconds as number) : 0,
    bandwidth: prog.cost.bandwidth,
    energy: prog.cost.energy,
    integrity: prog.cost.integrity,
    credits: prog.cost.credits,
    maxCharges: prog.maxCharges,
    shape: "none",
    reach: 0,
    radius: 0,
    width: 0,
    speed: 0,
    delay: 0,
    affects: [],
    multi: false,
    damage: 0,
    stun: 0,
    root: 0,
    slow: 0,
    push: 0,
    pull: 0,
    rider: false,
    needsLow: 0,
    heal: 0,
    shield: 0,
    attackBuff: false,
    statBuff: false,
    haste: false,
    ally: false,
    move: "none",
    moveDistance: 0,
    blink: false,
    teleport: false,
    neutralControl: false,
    hostile: false,
  };
  // `mul`: how often the node runs per use on one unit. `side`: who the effects below land on.
  const walk = (idx: number, mul: number, side: "owner" | "enemy" | "ally", low: number): void => {
    const n = prog.nodes[idx];
    const q = resolvedParams(n, stats);
    const kids = (slot: string, m: number, s: "owner" | "enemy" | "ally" = side, l: number = low): void => {
      for (const k of n.kids[slot] ?? []) walk(k, m, s, l);
    };
    const shape = HOSTILE_DELIVERIES[n.block];
    if (shape !== undefined) {
      const hostileSide = q.side !== "ally";
      if (hostileSide && p.shape === "none" && (n.atCast || n.block === "del.nova" || n.block === "del.attack")) {
        p.shape = shape;
        p.affects = (q.affects as string[]).slice();
        if (shape === "target") p.reach = q.range as number;
        else if (shape === "line") {
          p.reach = q.range as number;
          p.width = q.width as number;
          p.speed = q.speed as number;
          const hit = n.kids.hit && n.kids.hit.length > 0 ? prog.nodes[n.kids.hit[0]].block : "hit.first";
          if (hit !== "hit.first") p.multi = true;
        } else if (shape === "lineArea") {
          p.reach = q.range as number;
          p.width = q.width as number;
          p.multi = true;
        } else if (shape === "cone") {
          p.reach = q.range as number;
          p.width = ((q.range as number) * (q.angle as number)) / 90;
          p.multi = true;
        } else if (shape === "circle") {
          p.reach = (q.range as number) + (q.radius as number);
          p.radius = q.radius as number;
          p.delay = q.delay as number;
          p.multi = true;
        } else if (shape === "nova") {
          p.reach = q.radius as number;
          p.radius = q.radius as number;
          p.multi = true;
        } else if (shape === "trap") {
          p.reach = q.range as number;
          p.radius = q.radius as number;
        } else if (shape === "global") {
          p.reach = 1000;
          p.multi = true;
        }
      }
      const s = hostileSide ? "enemy" : "ally";
      if (n.block === "del.attack") kids("onHit", mul * (q.count as number), s);
      else if (n.block === "del.line") {
        kids("onHit", mul, s);
        kids("onEnd", mul * 0.5, s);
      } else if (n.block === "del.circle") {
        kids("effects", mul, s);
        kids("atPoint", mul, s);
      } else if (n.block === "wld.trap") kids("onTrigger", mul * 0.3, s);
      else kids("effects", mul, s);
      if (n.block === "del.attack") p.attackBuff = true;
      return;
    }
    switch (n.block) {
      case "act.active":
        kids("do", mul);
        break;
      case "act.channel":
        kids("onStart", mul);
        kids("onTick", mul * Math.max(1, Math.floor((q.seconds as number) / (q.interval as number))));
        kids("onComplete", mul);
        break;
      case "act.toggle":
        kids("while", mul);
        break;
      case "act.passive":
        kids("standing", mul);
        break;
      case "del.self":
        // Hostile effects in here are drawbacks the owner accepts; they are no reason to cast.
        for (const k of n.kids.effects ?? []) if (!prog.nodes[k].spec.hostile) walk(k, mul, "owner", low);
        break;
      case "del.target_ally":
        p.ally = true;
        kids("effects", mul, "ally");
        break;
      case "del.delay":
        kids("then", mul * (q.repeat as number));
        break;
      case "wld.zone": {
        const hostileSide = q.side !== "ally";
        if (hostileSide && p.shape === "none") {
          p.shape = "nova";
          p.reach = q.radius as number;
          p.radius = q.radius as number;
          p.affects = (q.affects as string[]).slice();
        }
        if (hostileSide) p.multi = true;
        // A unit that walks out takes the first pulses only.
        const pulses = Math.max(1, Math.min(3, Math.floor((q.seconds as number) / (q.interval as number))));
        kids("effects", mul * pulses, hostileSide ? "enemy" : "ally");
        break;
      }
      case "cnd.hp": {
        const below = q.who === "target" && q.below !== undefined ? (q.below as number) : low;
        kids("then", mul, side, below);
        kids("else", mul * 0.3, side, low);
        break;
      }
      case "cnd.time_in_state":
      case "cnd.target_status":
      case "cnd.facing":
      case "cnd.isolation":
      case "cnd.line_of_sight":
      case "cnd.distance":
      case "cnd.terrain":
        kids("then", mul * 0.5);
        kids("else", mul * 0.5);
        break;
      case "del.split":
      case "del.chain":
        p.multi = true;
        kids("effects", mul, "enemy");
        break;
      case "stk.stack":
        kids("onAdd", mul);
        kids("onThreshold", mul / Math.max(1, (q.threshold as number | undefined) ?? 1));
        kids("onConsume", mul);
        if (side === "enemy") p.rider = true;
        break;
      case "dmg.direct": {
        const d = (amountOf(q.amount as Amount, stats) + (q.pctOf === "none" ? 0 : (q.pct as number) * REF_TARGET * (q.pctOf === "max" ? 1 : 0.5))) * mul;
        if (side === "enemy") {
          p.damage += d;
          if (low > 0 && d > 0) p.needsLow = Math.max(p.needsLow, low);
        }
        break;
      }
      case "dmg.dot":
        if (side === "enemy") p.damage += (amountOf(q.amount as Amount, stats) + (q.pctOf === "none" ? 0 : (q.pct as number) * REF_TARGET * 0.6)) * Math.min(q.seconds as number, 4) * Math.min(mul, 1.5);
        break;
      case "dmg.execute":
        if (side === "enemy") {
          p.needsLow = Math.max(p.needsLow, q.threshold as number);
          p.damage += (q.threshold as number) * REF_TARGET * mul;
        }
        break;
      case "dmg.echo":
        if (side === "enemy") {
          p.damage += ((q.flat as number) + (q.pct as number) * 180) * mul;
          p.rider = true;
        }
        break;
      case "cc.stun":
      case "cc.airborne":
      case "cc.taunt":
      case "cc.fear":
      case "cc.charm":
      case "cc.sleep":
      case "cc.suppress":
      case "cc.polymorph":
      case "cc.banish":
      case "cc.forced_attack":
        if (side === "enemy") p.stun = Math.max(p.stun, q.seconds as number);
        break;
      case "cc.time_stop":
        if (p.shape === "none") {
          p.shape = "circle";
          p.reach = (q.range as number) + (q.radius as number);
          p.radius = q.radius as number;
          p.affects = ["operative"];
          p.multi = true;
        }
        p.stun = Math.max(p.stun, q.seconds as number);
        break;
      case "cc.root":
        if (side === "enemy") p.root = Math.max(p.root, q.seconds as number);
        break;
      case "cc.slow":
        if (side === "enemy") p.slow = Math.max(p.slow, (q.pct as number) * (q.seconds as number));
        break;
      case "cc.knockback":
        if (side === "enemy") p.push = Math.max(p.push, q.distance as number);
        break;
      case "cc.pull":
        if (side === "enemy") p.pull = Math.max(p.pull, q.distance as number);
        break;
      case "mob.swap":
        if (side === "enemy") p.pull = Math.max(p.pull, 4);
        break;
      case "st.debuff":
      case "st.vulnerable":
      case "cc.silence":
      case "cc.blind":
      case "cc.disarm":
      case "cc.ground":
      case "cc.break":
      case "cc.tether":
      case "st.heal_reduction":
      case "st.steal":
      case "vis.reveal":
      case "frm.copy":
        if (side === "enemy") p.rider = true;
        break;
      case "msc.neutral_interaction":
        p.neutralControl = true;
        if (side === "enemy") p.rider = true;
        break;
      case "def.heal":
        p.heal += amountOf(q.amount as Amount, stats) * mul;
        break;
      case "def.shield":
        p.shield += amountOf(q.amount as Amount, stats) * mul;
        break;
      case "def.damage_reduction":
      case "def.invulnerable":
      case "def.stasis":
      case "def.untargetable":
      case "def.health_floor":
      case "def.spell_shield":
      case "def.cleanse":
      case "def.evasion":
      case "def.projectile_block":
      case "def.revive":
      case "def.rewind":
        if (side !== "enemy") p.shield += 150 * mul;
        break;
      case "def.lifesteal":
        p.attackBuff = true;
        break;
      case "st.buff":
        if (q.stat === "weaponPower" || q.stat === "fireRate") p.attackBuff = true;
        else p.statBuff = true;
        break;
      case "frm.stance":
        if (q.gainStat === "weaponPower" || q.gainStat === "fireRate") p.attackBuff = true;
        else p.statBuff = true;
        break;
      case "st.boost":
      case "cd.reduce":
      case "cd.reset":
      case "vis.true_sight":
      case "vis.disguise":
      case "vis.remote_view":
      case "wld.sensor":
      case "wld.pet":
      case "wld.clone":
      case "wld.decoy":
      case "wld.smoke":
      case "wld.pickup":
      case "ter.brush":
      case "mob.portal":
        p.statBuff = true;
        break;
      case "wld.turret":
        if (p.shape === "none") {
          p.shape = "circle";
          p.reach = (q.range as number) + (q.attackRange as number);
          p.radius = q.attackRange as number;
          p.affects = ["operative", "drone"];
          p.multi = true;
        }
        p.damage += amountOf(q.amount as Amount, stats) * 3 * mul;
        break;
      case "wld.wall":
      case "wld.enclosure":
        if (q.stopsMove === "none") {
          // Stops projectiles only: a screen to retreat behind, used like a shield (cast towards the own base).
          if (side !== "enemy") p.shield += 150 * mul;
          break;
        }
        if (p.shape === "none") {
          p.shape = "circle";
          const rad = n.block === "wld.enclosure" ? (q.radius as number) : (q.width as number) * 0.5;
          p.reach = (q.range as number) + rad;
          p.radius = rad;
          p.affects = ["operative"];
          p.multi = true;
        }
        p.root = Math.max(p.root, 1);
        p.rider = true;
        break;
      case "mob.haste":
      case "vis.stealth":
      case "vis.camouflage":
      case "mob.terrain_pass":
        p.haste = true;
        break;
      case "mob.dash":
        p.move = q.toward as "aim" | "target" | "away";
        p.moveDistance = q.distance as number;
        break;
      case "mob.leap":
        p.move = "aim";
        p.moveDistance = q.distance as number;
        break;
      case "mob.grapple":
        p.move = "aim";
        p.moveDistance = q.range as number;
        kids("onHit", mul, "enemy");
        break;
      case "mob.blink":
        p.move = "aim";
        p.moveDistance = q.distance as number;
        p.blink = true;
        break;
      case "mob.return":
        p.move = "aim";
        p.moveDistance = 6;
        p.blink = true;
        break;
      case "mob.teleport":
        p.teleport = true;
        break;
      default:
        break;
    }
  };
  walk(0, 1, "owner", 0);
  p.hostile = p.damage > 0 || p.stun > 0 || p.root > 0 || p.slow > 0 || p.push > 0 || p.pull > 0 || p.rider;
  return p;
}
