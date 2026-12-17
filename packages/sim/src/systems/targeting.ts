// Shared target rules: who may be attacked by whom.
import type { Entity } from "../types.ts";
import { PROT_STASIS, PROT_UNTARGETABLE } from "../types.ts";
import { seenByTeam } from "../world/entity.ts";

// Sensors (M5) and destructible walls/traps (maxHp > 0) have Integrity and can be attacked by Operatives.
function isUnitKind(e: Entity): boolean {
  if (e.kind === "zone") return e.maxHp > 0 && e.obj !== null && e.obj.type === "zone" && (e.obj.mode === "wall" || e.obj.mode === "trap");
  return e.kind === "operative" || e.kind === "drone" || e.kind === "structure" || e.kind === "neutral" || e.kind === "sensor";
}

/** Target that exists, lives and can take damage right now. */
export function isAttackable(t: Entity): boolean {
  return t.alive && !t.removed && !t.inert && t.vulnerable && (t.prot & (PROT_UNTARGETABLE | PROT_STASIS)) === 0 && isUnitKind(t);
}

/** Autonomous units (Drones, structures, summons) only ever attack enemy combat units that their team sees. */
export function isEnemyTarget(a: Entity, t: Entity): boolean {
  return isAttackable(t) && t.kind !== "sensor" && t.kind !== "zone" && t.team !== a.team && t.team !== 2 && seenByTeam(t, a.team);
}

/**
 * Why an Operative may not attack a target, or null if it may. Own Drones are legal targets only with the
 * explicit `allowOwn` switch of the command (deny); nothing else on the own team can be attacked.
 */
export function attackBlockReason(a: Entity, t: Entity | undefined, allowOwn: boolean): string | null {
  // A handle that no longer resolves and a living target out of sight must look the same to the player:
  // otherwise old handles could be probed to learn whether an unseen unit is still alive.
  if (!t || t.removed) return "notVisible";
  if (t.id === a.id) return "self";
  if (t.team === a.team) {
    if (t.kind !== "drone") return "friendly";
    if (!allowOwn) return "ownDroneNeedsAllowOwn";
  } else if (!seenByTeam(t, a.team)) {
    return "notVisible";
  }
  if (!isUnitKind(t)) return "notTargetable";
  // The Relay is held by standing at it; it cannot be attacked (M5; before, placeholders answered "notImplemented").
  if (t.inert) return "notTargetable";
  if (!t.alive) return "dead";
  if ((t.prot & (PROT_UNTARGETABLE | PROT_STASIS)) !== 0) return "untargetable";
  if (!t.vulnerable) return "invulnerable";
  return null;
}
