// The generic casting tactic: plays any legal build from what its definitions say (analyse.ts). Once per window
// it picks at most one cast, in this order:
//
//   1. stay alive   heal and shield when hurt, flee with dashes, blinks and haste, peel with control
//   2. finish       executes and conditional damage on a target that is low enough
//   3. combine      control first, then everything dodgeable while the target is held, then the rest;
//                   a second control only when the first is about to end (a chain, not an overlap)
//   4. poke         sure hits always, dodgeable ones while resources are above half
//   5. commit       gap closers and pulls into a fight the bot expects to win; attack buffs while attacking
//   6. farm, siege  areas and piercing shots on Drone waves, structure damage on structures, with resources
//                   kept back for the next fight
//
// It reads charges, costs, ranges and shapes from the definitions and the view. It is not a clever player; it is
// meant to show what a build can do, so that the league measures the build and not a hand-written script.
import type { Command, EntityView, PlayerView, StructureView } from "@cyberlane/sim";
import type { Play } from "./analyse.ts";
import { analyse } from "./analyse.ts";
import type { Brain } from "./brain.ts";
import { dist } from "./geometry.ts";

export interface TacticState {
  plays: Play[];
  revision: number;
  /** Fingerprint of any currently borrowed (`frm.copy`) definitions so `plays` refreshes when a copy lands or expires. */
  borrowedSig: string;
  /** Tick of the last cast per Program: the view shows the spent charge one window later. */
  castAt: Record<string, number>;
  /** A target the bot has just put a sure control on, until the view shows it. */
  lockId: number;
  lockUntil: number;
  /** Program that is not an attack and takes the bot home (cast by home.ts). */
  uplink: string | null;
  /**
   * Per Program, how its dodgeable casts at Operatives have fared lately (a running share between 0 and 1) and
   * whether the last one is still waiting for its hit: against an opponent who does not step aside, a shot that
   * could be dodged is worth firing anyway.
   */
  landed: Record<string, number>;
  waiting: Record<string, number>;
}

export function createTacticState(uplink: string | null): TacticState {
  return { plays: [], revision: -1, borrowedSig: "", castAt: {}, lockId: -1, lockUntil: 0, uplink, landed: {}, waiting: {} };
}

/** Reads from the window's events which of the bot's dodgeable casts found an Operative. */
function observeHits(b: Brain, view: PlayerView, st: TacticState): void {
  const me = view.self;
  for (const ev of view.events) {
    if (ev.type !== "damage" || ev.attacker !== me.id || ev.program === null || ev.program === undefined) continue;
    if (st.waiting[ev.program] === undefined) continue;
    const t = view.entities.find((e) => e.id === ev.target);
    if (!t || t.kind !== "operative") continue;
    st.landed[ev.program] = (st.landed[ev.program] ?? 0.5) * 0.7 + 0.3;
    delete st.waiting[ev.program];
  }
  // A cast that has not hit within two seconds has missed.
  for (const id of Object.keys(st.waiting)) {
    if (view.tick - st.waiting[id] > 2 * b.init.tickRate) {
      st.landed[id] = (st.landed[id] ?? 0.5) * 0.7;
      delete st.waiting[id];
    }
  }
}

function refresh(b: Brain, view: PlayerView, st: TacticState): void {
  const me = view.self;
  let sig = "";
  for (const ps of me.programs) if (ps.borrowed) sig += `${ps.id}:${ps.borrowed.name};`;
  if (st.revision === me.revision && st.borrowedSig === sig) return;
  st.revision = me.revision;
  st.borrowedSig = sig;
  st.plays = [];
  const stats = {
    weaponPower: me.attackDamage,
    compute: me.compute,
    maxIntegrity: me.maxIntegrity,
    fireRate: me.attackCooldown > 0 ? b.init.tickRate / me.attackCooldown : 1,
    attackRange: me.attackRange,
    projectileSpeed: me.projectileSpeed,
    critChance: me.critChance,
    lifesteal: me.lifesteal,
    kineticPen: me.kineticPen,
    techPen: me.techPen,
    regen: me.regen,
    plating: me.plating,
    firewall: me.firewall,
    radius: me.radius,
    resilience: me.resilience,
    healPower: me.healPower,
    moveSpeed: me.moveSpeed,
    visionRange: me.visionRange,
    bandwidth: me.maxBandwidth,
    bandwidthRegen: me.bandwidthRegen,
    energy: me.maxEnergy,
    energyRegen: me.energyRegen,
    rechargeHaste: me.rechargeHaste,
  };
  for (const def of me.build.programs) {
    const ps = me.programs.find((s) => s.id === def.id);
    const activeDef = ps?.borrowed ?? def;
    const r = b.preview.validate(activeDef);
    if (r.program) st.plays.push(analyse(r.program, stats));
  }
}

function ready(b: Brain, view: PlayerView, st: TacticState, p: Play): boolean {
  const me = view.self;
  if (p.kind === "passive" || p.teleport || p.id === st.uplink) return false;
  if (p.bandwidth > me.bandwidth || p.energy > me.energy || p.integrity >= me.integrity || p.credits > me.credits) return false;
  if (p.groundMobility && me.rooted) return false;
  // Silenced: no cast is accepted, except switching a toggle off.
  if (me.effects.some((f) => f.kind === "silence")) return false;
  if (view.tick - (st.castAt[p.id] ?? -1000) < 2 * b.init.windowTicks) return false;
  for (const s of me.programs) if (s.id === p.id) return s.charges >= 1 || s.stage > 0;
  return false;
}

/** Share of the scarcer resource the bot would have left after the cast, 1 if the Program costs nothing. */
function reserveAfter(view: PlayerView, p: Play): number {
  const me = view.self;
  let r = 1;
  if (p.bandwidth > 0) r = Math.min(r, (me.bandwidth - p.bandwidth) / Math.max(1, me.maxBandwidth));
  if (p.energy > 0) r = Math.min(r, (me.energy - p.energy) / Math.max(1, me.maxEnergy));
  if (p.integrity > 0) r = Math.min(r, (me.integrity - p.integrity) / Math.max(1, me.maxIntegrity) - 0.3);
  // Credits are for the build: a use that costs them is for sure hits in fights, never for farming or poking.
  if (p.credits > 0) r = Math.min(r, 0.2);
  return r;
}

function lead(b: Brain, e: EntityView, seconds: number): { x: number; y: number } {
  const s = b.seen[e.id];
  if (!s || e.disabled || e.rooted) return { x: e.x, y: e.y };
  return { x: e.x + s.vx * seconds, y: e.y + s.vy * seconds };
}

/** Ticks for which a unit is visibly held (stunned, knocked up or rooted). */
function heldTicks(e: EntityView): number {
  let t = 0;
  for (const f of e.effects) {
    if ((f.kind === "stun" || f.kind === "airborne" || f.kind === "root") && f.hostile) t = Math.max(t, f.ticksLeft ?? 0);
  }
  if (t === 0 && (e.disabled || e.rooted)) t = 2;
  return t;
}

/** Distance inside which a travelling shot cannot be walked out of (docs/architecture.md, section 6). */
function sureDistance(b: Brain, p: Play, target: EntityView): number {
  const speed = Math.max(0.5, target.moveSpeed);
  const reaction = (2 * b.init.windowTicks) / b.init.tickRate;
  return Math.max(0, p.speed * ((p.width / 2 + target.radius) / speed + reaction - p.windup));
}

/** True if the hostile part of `p` can touch `e` from where the bot stands. */
function reaches(view: PlayerView, p: Play, e: { x: number; y: number; radius: number }, cls: string): boolean {
  if (p.affects.indexOf(cls) < 0) return false;
  const me = view.self;
  const edge = dist(e.x, e.y, me.x, me.y) - e.radius;
  // A cast that names a unit needs that unit in cast range, whatever else the Program does.
  if (p.aim === "enemy" && (p.castClasses.indexOf(cls) < 0 || edge > p.castRange - 0.2)) return false;
  switch (p.shape) {
    case "target":
      return p.aim === "enemy";
    case "line":
      return edge <= p.reach * 0.92;
    case "lineArea":
    case "cone":
      return edge <= p.reach - 0.3;
    case "circle":
      return edge <= p.reach - p.radius * 0.5;
    case "nova":
      return edge <= p.radius * 0.85;
    case "trap":
      return edge <= p.reach;
    case "global":
      return true;
    default:
      return false;
  }
}

/** Whether a cast now lands for certain on an Operative, short of a blink. */
function sure(b: Brain, view: PlayerView, p: Play, e: EntityView, held: boolean): boolean {
  if (p.shape === "target" || p.shape === "global") return true;
  if (held) return p.windup + p.delay <= 0.8;
  const me = view.self;
  const d = dist(e.x, e.y, me.x, me.y);
  if (p.shape === "line") return d <= sureDistance(b, p, e);
  const warning = p.windup + p.delay;
  if (p.shape === "circle") return warning <= 0.2 + (p.radius * 0.5) / Math.max(0.5, e.moveSpeed);
  if (p.shape === "nova" || p.shape === "cone" || p.shape === "lineArea") return warning <= 0.3;
  return false;
}

/** The cast command for a hostile Program on an Operative. */
function castAt(b: Brain, view: PlayerView, p: Play, e: EntityView): Command {
  const me = view.self;
  if (p.aim === "enemy") return { type: "cast", program: p.id, target: e.id };
  if (p.aim === "none") return { type: "cast", program: p.id };
  const d = dist(e.x, e.y, me.x, me.y);
  const t = p.windup + (p.shape === "line" ? d / Math.max(1, p.speed) : p.delay) + 0.1;
  const at = lead(b, e, t);
  return { type: "cast", program: p.id, x: at.x, y: at.y };
}

function castOnPlace(p: Play, x: number, y: number, id: number | null): Command | null {
  if (p.aim === "enemy") return id === null ? null : { type: "cast", program: p.id, target: id };
  if (p.aim === "none") return { type: "cast", program: p.id };
  if (p.aim === "point") return { type: "cast", program: p.id, x, y };
  return null;
}

function enemyOperatives(b: Brain, view: PlayerView): EntityView[] {
  const me = view.self;
  const out = view.entities.filter((e) => e.kind === "operative" && e.team !== b.init.team && e.integrity > 0);
  out.sort((p, q) => dist(p.x, p.y, me.x, me.y) - dist(q.x, q.y, me.x, me.y) || p.id - q.id);
  return out;
}

/** The Drone of an enemy wave with most others around it, if at least three stand within `range`. */
function waveCentre(b: Brain, view: PlayerView, range: number, spread: number): { at: EntityView; count: number } | null {
  const me = view.self;
  const drones = view.entities.filter((e) => e.kind === "drone" && e.team !== b.init.team && dist(e.x, e.y, me.x, me.y) <= range);
  if (drones.length < 3) return null;
  let best: EntityView | null = null;
  let bestN = 0;
  for (const d of drones) {
    let n = 0;
    for (const o of drones) if (dist(d.x, d.y, o.x, o.y) <= spread) n++;
    if (n > bestN || (n === bestN && best !== null && d.id < best.id)) {
      best = d;
      bestN = n;
    }
  }
  return best === null ? null : { at: best, count: bestN };
}

function isControl(p: Play): boolean {
  return p.stun > 0 || p.root > 0;
}

/** The cast the bot wants to make in this window, or null. */
export function tacticCommand(b: Brain, view: PlayerView, st: TacticState): Command | null {
  const me = view.self;
  observeHits(b, view, st);
  if (!me.alive || me.disabled || me.casting !== null) return null;
  refresh(b, view, st);
  if (st.plays.length === 0) return null;
  const hz = b.init.tickRate;
  const share = me.integrity / me.maxIntegrity;
  const foes = enemyOperatives(b, view);
  const nearest = foes.length > 0 ? foes[0] : null;
  const nearestD = nearest ? dist(nearest.x, nearest.y, me.x, me.y) : Infinity;
  const hit = view.tick - b.attackedTick <= hz;
  const underFire = hit || nearestD <= 8;
  const fleeing = b.mode === "home" && !me.inBase;
  const done = (p: Play, cmd: Command | null): Command | null => {
    if (cmd !== null) st.castAt[p.id] = view.tick;
    return cmd;
  };
  // Toggles are on for fights and off in between, to save their upkeep.
  for (const p of st.plays) {
    if (p.kind !== "toggle" || p.aim !== "none") continue;
    const state = me.programs.find((s) => s.id === p.id);
    if (!state || view.tick - (st.castAt[p.id] ?? -1000) < 4 * b.init.windowTicks) continue;
    const want = b.mode === "field" && nearestD <= 10;
    if (state.on !== want && (!want || ready(b, view, st, p))) return done(p, { type: "cast", program: p.id });
  }
  const usable = st.plays.filter((p) => p.kind !== "toggle" && ready(b, view, st, p));
  if (usable.length === 0) return null;
  const selfCast = (p: Play): Command | null => {
    // Helpful Programs land on the owner; a movement part needs a point, which is the way home.
    if (p.aim === "none" || p.aim === "ally") return { type: "cast", program: p.id };
    if (p.aim === "point") return { type: "cast", program: p.id, x: b.spawn.x, y: b.spawn.y };
    return null;
  };

  // ---- 1. stay alive
  for (const p of usable) {
    if (p.hostile && p.aim === "enemy") continue;
    if (p.heal > 0 && share < 0.6 && me.maxIntegrity - me.integrity >= Math.min(p.heal, 150) * 0.6) return done(p, selfCast(p));
    if (p.shield > 0 && share < 0.85 && underFire) return done(p, selfCast(p));
  }
  if (fleeing && nearest !== null && nearestD <= 10) {
    for (const p of usable) {
      if (p.move === "aim" && !p.hostile) return done(p, { type: "cast", program: p.id, x: b.spawn.x, y: b.spawn.y });
      if (p.move === "away" && p.aim !== "enemy") return done(p, { type: "cast", program: p.id, x: nearest.x, y: nearest.y });
      if (p.haste && !p.hostile) return done(p, selfCast(p));
    }
    // Peel: hold or push whoever is chasing.
    for (const p of usable) {
      if ((isControl(p) || p.slow > 0 || p.push > 0) && p.pull === 0 && p.move !== "target" && reaches(view, p, nearest, "operative")) return done(p, castAt(b, view, p, nearest));
    }
    // Leaving does not mean holding fire: what lands for certain is still cast on the way out.
    const low = nearest.integrity / Math.max(1, nearest.maxIntegrity);
    for (const p of usable) {
      if (p.damage <= 0 || p.move !== "none" || p.pull > 0 || p.channel > 0 || p.windup > 0.3) continue;
      if (p.needsLow > 0 && low > p.needsLow) continue;
      if (reaches(view, p, nearest, "operative") && sure(b, view, p, nearest, heldTicks(nearest) > 0)) return done(p, castAt(b, view, p, nearest));
    }
    return null;
  }

  // ---- 2 to 5: fights
  if (b.mode === "field" && foes.length > 0) {
    const inReach = (e: EntityView): boolean => usable.some((p) => p.hostile && reaches(view, p, e, "operative"));
    let focus: EntityView | null = null;
    for (const e of foes) {
      if (!inReach(e)) continue;
      const held = heldTicks(e) > 0 || (st.lockId === e.id && view.tick < st.lockUntil);
      if (held) {
        focus = e;
        break;
      }
      if (focus === null || e.integrity < focus.integrity) focus = e;
    }
    if (focus !== null) {
      const f = focus;
      const fShare = f.integrity / Math.max(1, f.maxIntegrity);
      const heldFor = Math.max(heldTicks(f), st.lockId === f.id ? st.lockUntil - view.tick : 0);
      const held = heldFor > 0;
      const can = usable.filter((p) => p.hostile && reaches(view, p, f, "operative") && (p.needsLow === 0 || fShare <= p.needsLow));
      const byDamage = (x: Play, y: Play): number => y.damage - x.damage;
      // 2. finish
      for (const p of can.filter((q) => q.needsLow > 0).sort(byDamage)) return done(p, castAt(b, view, p, f));
      const plain = can.filter((q) => q.needsLow === 0 && q.move !== "target" && q.pull === 0);
      const controls = plain.filter(isControl).sort((x, y) => y.stun + y.root - (x.stun + x.root));
      const hasFollowUp = st.plays.some((q) => q.damage > 0 && !isControl(q));
      if (held) {
        // 3. combine: while the target is held, what it could otherwise dodge goes first, then the rest.
        const follow = plain.filter((q) => !isControl(q) && q.damage > 0 && sure(b, view, q, f, true)).sort((x, y) => (y.shape === "target" ? 0 : 1) - (x.shape === "target" ? 0 : 1) || byDamage(x, y));
        for (const p of follow) return done(p, castAt(b, view, p, f));
        // A chain: the next control when this one is about to run out.
        if (heldFor <= 2 * b.init.windowTicks) {
          for (const p of controls) {
            if (!sure(b, view, p, f, true)) continue;
            st.lockId = f.id;
            st.lockUntil = view.tick + Math.round((p.windup + p.delay + Math.max(p.stun, p.root)) * hz);
            return done(p, castAt(b, view, p, f));
          }
        }
      } else {
        // Control before damage: a sure control opens, and the follow-up comes while it lasts.
        for (const p of controls) {
          const certain = sure(b, view, p, f, false);
          if (!certain && !(reserveAfter(view, p) >= 0.4 || !hasFollowUp)) continue;
          if (certain) {
            st.lockId = f.id;
            st.lockUntil = view.tick + Math.round((p.windup + p.delay + Math.max(p.stun, p.root)) * hz) + b.init.windowTicks;
          }
          return done(p, castAt(b, view, p, f));
        }
      }
      // 4. poke: sure hits always; dodgeable ones while there is plenty left for the next fight.
      const rest = plain.filter((q) => !isControl(q)).sort(byDamage);
      for (const p of rest) if (sure(b, view, p, f, held)) return done(p, castAt(b, view, p, f));
      for (const p of rest) {
        // The more of these casts have landed lately, the less has to be kept back.
        const need = 0.6 - 0.5 * (st.landed[p.id] ?? 0.5);
        if (reserveAfter(view, p) < need) continue;
        st.waiting[p.id] = view.tick;
        return done(p, castAt(b, view, p, f));
      }
      // 5. commit: only onto a target that is weaker, and not from a retreat.
      const wants = fShare <= share + 0.15 && share > b.persona.retreatAt + 0.15;
      if (wants) for (const p of can.filter((q) => q.move === "target" || q.pull > 0)) return done(p, castAt(b, view, p, f));
    }
    // A gap closer with a free aim, toward a weaker target just out of reach.
    if (nearest !== null && nearestD <= 14 && nearest.integrity / Math.max(1, nearest.maxIntegrity) <= share + 0.1 && share > b.persona.retreatAt + 0.2) {
      for (const p of usable) {
        if (p.move === "aim" && p.hostile && nearestD - nearest.radius <= p.moveDistance + Math.max(p.reach, 2)) return done(p, { type: "cast", program: p.id, x: nearest.x, y: nearest.y });
      }
    }
  }

  // ---- attack buffs: while shooting at something that is worth it
  if (me.order === "attack" && me.targetId !== null && me.attackReadyIn <= 6) {
    const t: EntityView | StructureView | undefined = view.entities.find((e) => e.id === me.targetId) ?? view.structures.find((s) => s.id === me.targetId);
    if (t !== undefined && t.kind !== "drone" && dist(t.x, t.y, me.x, me.y) <= me.attackRange + t.radius + 0.5) {
      const cls = t.kind === "operative" ? "operative" : t.kind === "neutral" ? "neutral" : "structure";
      for (const p of usable) {
        if (!p.attackBuff || (p.hostile && p.shape !== "attack")) continue;
        if (p.shape === "attack" && p.affects.indexOf(cls) < 0) continue;
        if (cls !== "operative" && reserveAfter(view, p) < 0.3) continue;
        const cmd = selfCast(p);
        if (cmd) return done(p, cmd);
      }
      // ---- 6b. siege: Program damage on a structure the bot is shooting at.
      if (cls === "structure") {
        for (const p of usable) {
          if (p.damage <= 0 || p.move !== "none" || p.affects.indexOf("structure") < 0 || reserveAfter(view, p) < 0.35) continue;
          if (!reaches(view, p, t, "structure")) continue;
          const cmd = castOnPlace(p, t.x, t.y, t.id);
          if (cmd) return done(p, cmd);
        }
      }
    }
  }

  // ---- 6a. farm: areas and piercing shots on a wave, while nobody is near enough to punish it
  if (b.mode === "field" && nearestD > 9) {
    for (const p of usable) {
      if (p.damage <= 0 || !p.multi || p.move !== "none" || p.affects.indexOf("drone") < 0 || reserveAfter(view, p) < 0.55) continue;
      if (p.shape === "nova") {
        const w = waveCentre(b, view, p.radius * 0.9, p.radius * 2);
        if (w && w.count >= 3) return done(p, { type: "cast", program: p.id });
        continue;
      }
      const spread = p.shape === "circle" ? Math.max(1.5, p.radius) : Math.max(2, p.width);
      const w = waveCentre(b, view, (p.shape === "circle" ? p.reach - p.radius : p.reach) * 0.9, spread);
      if (w === null || w.count < 3) continue;
      const cmd = castOnPlace(p, w.at.x, w.at.y, w.at.id);
      if (cmd && (p.aim !== "enemy" || p.castClasses.indexOf("drone") >= 0)) return done(p, cmd);
    }
  }

  // ---- neutral camp interaction: commandeer or bribe a visible camp monster in range
  if (b.mode === "field") {
    for (const p of usable) {
      if (!p.neutralControl) continue;
      const neutral = view.entities.find((e) => e.kind === "neutral" && e.integrity > 0 && reaches(view, p, e, "neutral"));
      if (neutral) {
        const cmd = castOnPlace(p, neutral.x, neutral.y, neutral.id);
        if (cmd) return done(p, cmd);
      }
    }
  }

  // ---- stat buffs and haste that are not for fleeing: before a fight that is about to start
  if (b.mode === "field" && nearest !== null && nearestD <= 9) {
    for (const p of usable) {
      if (p.hostile || p.heal > 0 || p.shield > 0 || p.move !== "none") continue;
      if ((p.statBuff || p.haste) && reserveAfter(view, p) >= 0.3) {
        const cmd = selfCast(p);
        if (cmd) return done(p, cmd);
      }
    }
  }
  return null;
}
