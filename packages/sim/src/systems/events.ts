// Events of a command window. Each event is recorded once as the truth (server side) and, filtered at the moment
// it happens, once per team that may perceive it. Entity references in team events are that team's aliases.
import type { DamageType, TeamName } from "../content/data.ts";
import type { DamageInstance, Entity, SourceKind, World } from "../types.ts";
import { displayAlias, isDisguisedFrom, seenByTeam } from "../world/entity.ts";

/** Authoritative record. Entity fields are real ids. Never handed to a client. */
export type SimEvent =
  | { type: "damage"; tick: number; targetId: number; amount: number; instance: DamageInstance }
  | { type: "kill"; tick: number; victimSeat: number; killerSeat: number; assistSeats: number[]; source: SourceKind }
  | { type: "lastHit"; tick: number; seat: number; entityId: number; subtype: string; denied: boolean; credits: number }
  | { type: "structure"; tick: number; structureId: number; mapId: string; change: StructureChange; byTeam: number }
  | { type: "wave"; tick: number; lane: number; wave: number }
  | { type: "camp"; tick: number; camp: number; seat: number }
  // M5. pickup: `originTeam` is the team that cleared the camp or whose member dropped the buff (-1 unknown);
  // `fresh` marks a camp's drop (the other kind is the buff of a dead holder).
  | { type: "pickup"; tick: number; seat: number; buff: string; originTeam: number; fresh: boolean }
  | { type: "buff"; tick: number; seat: number; buff: string; change: "expired" | "dropped" }
  | { type: "objective"; tick: number; objective: "relay" | "wrecker"; change: ObjectiveChange; team: number; from: number; lane: number; seat?: number; entityId?: number }
  | { type: "purchase"; tick: number; seat: number; cost: number; refund: number }
  | { type: "cast"; tick: number; seat: number; program: string }
  | { type: "matchEnd"; tick: number; winner: number };

export type StructureChange = "destroyed" | "down" | "restored";
/** Relay: captured. Wrecker: spawned (it stands in its pit), taken (destroyed by a team), joined (its mech set off). */
export type ObjectiveChange = "captured" | "spawned" | "taken" | "joined";

/** What a team or a single player may perceive. Entity fields are aliases; null means "not known to you". */
export type ViewEvent =
  | {
      type: "damage";
      tick: number;
      target: number;
      /** Null if the attacker was not visible to your team. */
      attacker: number | null;
      amount: number;
      damageType: DamageType;
      sourceKind: SourceKind;
      /**
       * M3: id of the Program that dealt the damage. Given only with the attacker (ids are unique per build and
       * builds are public, so the id alone would name an unseen owner); null for basic attacks.
       */
      program?: string | null;
      /** M3: part of the damage that a shield took. */
      absorbed?: number;
      /** A critical basic attack, when its attacker is visible. */
      critical?: boolean;
    }
  | {
      type: "attack";
      tick: number;
      attacker: number;
      target: number | null;
      /** Handles of secondary split-volley targets (del.split) around the primary target that your team sees. */
      extraTargets?: number[];
    }
  | {
      type: "attackArc";
      tick: number;
      /** Null if the attacker was not visible to your team. */
      attacker: number | null;
      /** Ordered handles of the visible units hit by a chaining arc (del.chain). */
      targets: number[];
      /** Id of the Program behind the chain; given only together with a visible attacker. */
      program: string | null;
    }
  | { type: "death"; tick: number; entity: number }
  | { type: "respawn"; tick: number; entity: number }
  | { type: "kill"; tick: number; victimSeat: number; killerSeat: number; assistSeats: number[] }
  | { type: "structure"; tick: number; structure: number; change: StructureChange }
  | { type: "wave"; tick: number; wave: number }
  /** A unit you see collected a buff. M5: `ticks` is how long the buff will last on it. */
  | { type: "pickup"; tick: number; entity: number; buff: string; implemented: boolean; ticks?: number }
  /**
   * M5, public: the Relay changed hands (`captured`, with the new holder), the Wrecker stands in its pit
   * (`spawned`, team null) or was taken (`taken`, with the team and the lane its mech will join).
   */
  | { type: "objective"; tick: number; objective: "relay" | "wrecker"; change: "captured" | "spawned" | "taken"; team: TeamName | null; lane: string | null }
  | { type: "credits"; tick: number; amount: number; reason: string }
  /**
   * Private, to the player who dealt the killing blow on a Drone or neutral (M2/M3 merge). `target` is the unit's
   * handle if your team saw it die; `denied` marks a deny of an own Drone (which pays you nothing); `credits` is
   * what the blow paid you.
   */
  | { type: "lastHit"; tick: number; target: number | null; kind: "drone" | "neutral"; subtype: string; denied: boolean; credits: number }
  | { type: "purchase"; tick: number; cost: number; refund?: number; credits: number; price?: number; revision?: number }
  | { type: "rejected"; tick: number; seq: number; command: string; reason: string; errors?: string[] }
  | { type: "matchEnd"; tick: number; winner: TeamName | "draw" }
  // ---- M3: Programs. A cast is perceived by whoever sees the caster when the command takes effect.
  | {
      type: "cast";
      tick: number;
      caster: number;
      /** Program id from the caster's public build. */
      program: string;
      /** Ticks of wind-up before the effect; 0 = at once. */
      windup: number;
      /** What the cast names: nothing, a point, or a unit (ally or enemy). */
      aim: "none" | "point" | "ally" | "enemy";
      /** The unit named, if your team sees it. */
      target: number | null;
      /** Aim point of the cast (for targeted casts: where the target stood). */
      x: number;
      y: number;
    }
  | { type: "castEnded"; tick: number; program: string; reason: string }
  | { type: "heal"; tick: number; target: number; amount: number; source?: number }
  // Answer to a quote command, to the asking seat only.
  | { type: "quote"; tick: number; seq: number; ok: boolean; cost: number; refund: number; price: number; revision: number; reason: string | null; errors: string[] };

export function clearWindowEvents(world: World): void {
  world.events.length = 0;
  world.teamEvents[0].length = 0;
  world.teamEvents[1].length = 0;
  for (const list of world.seatEvents) list.length = 0;
}

function toTeams(world: World, make: (team: 0 | 1) => ViewEvent | null): void {
  const a = make(0);
  if (a) world.teamEvents[0].push(a);
  const b = make(1);
  if (b) world.teamEvents[1].push(b);
}

/** Public events go to both teams unchanged. */
export function emitPublic(world: World, ev: ViewEvent): void {
  world.teamEvents[0].push(ev);
  world.teamEvents[1].push(ev);
}

export function emitPrivate(world: World, seat: number, ev: ViewEvent): void {
  world.seatEvents[seat].push(ev);
}

/** A team perceives damage if it sees the target; it learns the attacker only if it sees the attacker too. */
export function emitDamage(world: World, target: Entity, attacker: Entity | undefined, inst: DamageInstance, dealt: number, absorbed = 0): void {
  world.events.push({ type: "damage", tick: world.tick, targetId: target.id, amount: dealt, instance: inst });
  toTeams(world, (team) => {
    if (!seenByTeam(target, team)) return null;
    // The owner's own team always knows whose Program it was; others only if they see the owner (and not disguised).
    const knowsAttacker = attacker !== undefined && seenByTeam(attacker, team) && !isDisguisedFrom(attacker, team);
    return {
      type: "damage",
      tick: world.tick,
      target: displayAlias(target, team),
      attacker: knowsAttacker ? displayAlias(attacker, team) : null,
      amount: dealt,
      damageType: inst.type,
      sourceKind: inst.sourceKind,
      program: knowsAttacker ? inst.programId : null,
      absorbed,
      ...(knowsAttacker && inst.critical ? { critical: true } : {}),
    };
  });
}

/** A team perceives an attack being launched only if it sees the attacker. Secondary split targets are fog-filtered. */
export function emitAttack(world: World, attacker: Entity, target: Entity, extraTargets?: Entity[]): void {
  toTeams(world, (team) => {
    if (!seenByTeam(attacker, team)) return null;
    let seenExtra: number[] | undefined;
    if (extraTargets !== undefined && extraTargets.length > 0) {
      for (let i = 0; i < extraTargets.length; i++) {
        const u = extraTargets[i];
        if (seenByTeam(u, team)) (seenExtra ??= []).push(displayAlias(u, team));
      }
    }
    const ev: Extract<ViewEvent, { type: "attack" }> = {
      type: "attack",
      tick: world.tick,
      attacker: displayAlias(attacker, team),
      target: seenByTeam(target, team) ? displayAlias(target, team) : null,
    };
    if (seenExtra !== undefined) ev.extraTargets = seenExtra;
    return ev;
  });
}

/**
 * Emits the ordered jump chain of a `del.chain` release. Each team receives only the targets it sees, in jump order;
 * if no target is visible, the team receives nothing. The attacker and Program id are named only if the team sees
 * the attacker (matching `emitDamage`, decision 54).
 */
export function emitAttackArc(world: World, attacker: Entity | undefined, targets: Entity[], programId: string | null): void {
  if (targets.length === 0) return;
  toTeams(world, (team) => {
    const seen: number[] = [];
    for (let i = 0; i < targets.length; i++) {
      const u = targets[i];
      if (seenByTeam(u, team)) seen.push(displayAlias(u, team));
    }
    if (seen.length === 0) return null;
    const knowsAttacker = attacker !== undefined && !attacker.removed && seenByTeam(attacker, team) && !isDisguisedFrom(attacker, team);
    return {
      type: "attackArc",
      tick: world.tick,
      attacker: knowsAttacker ? displayAlias(attacker, team) : null,
      targets: seen,
      program: knowsAttacker ? programId : null,
    };
  });
}

/**
 * A cast is perceived by the teams that see the caster at that moment, with its aim: the wind-up is the warning
 * a dodging script works with. A cast from the fog is not perceived; what it creates is seen when it enters vision.
 */
export function emitCast(world: World, caster: Entity, program: string, windup: number, target: Entity | undefined, x: number, y: number, aim: "none" | "point" | "ally" | "enemy"): void {
  world.events.push({ type: "cast", tick: world.tick, seat: caster.seat, program });
  toTeams(world, (team) => {
    if (!seenByTeam(caster, team)) return null;
    // The aim point of a cast on a unit is that unit's position: it is given only to a team that sees the unit.
    const seesTarget = target !== undefined && seenByTeam(target, team);
    const known = target === undefined || seesTarget;
    return {
      type: "cast",
      tick: world.tick,
      caster: displayAlias(caster, team),
      program,
      windup,
      aim,
      target: seesTarget ? displayAlias(target as Entity, team) : null,
      x: known ? x : caster.x,
      y: known ? y : caster.y,
    };
  });
}

/** Healing is perceived by the teams that see the unit healed. */
export function emitHeal(world: World, target: Entity, amount: number, source?: Entity): void {
  if (amount <= 0) return;
  toTeams(world, (team) => {
    if (!seenByTeam(target, team)) return null;
    const knowsSource = source && seenByTeam(source, team) && !isDisguisedFrom(source, team);
    return {
      type: "heal",
      tick: world.tick,
      target: displayAlias(target, team),
      amount,
      ...(knowsSource ? { source: displayAlias(source, team) } : {}),
    };
  });
}

export function emitSeen(world: World, type: "death" | "respawn", e: Entity): void {
  toTeams(world, (team) => (seenByTeam(e, team) ? { type, tick: world.tick, entity: displayAlias(e, team) } : null));
}

export function emitStructureChange(world: World, s: Entity, change: StructureChange): void {
  toTeams(world, (team) => ({ type: "structure", tick: world.tick, structure: s.alias[team], change }));
}
