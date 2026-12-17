// Lineage of Program damage: who owns it, which Program dealt it, and through which chain of blocks it came
// about. Damage keeps this for as long as it exists, also after its owner died or rebuilt (v2 sections 11, 12).
import type { DamageInstance } from "../types.ts";

export interface Lineage {
  /** Seat of the owning player. */
  seat: number;
  programId: string;
  /** Id of the execution (one cast or one trigger firing) and of the causal root it belongs to. */
  execId: number;
  activationId: number;
  /** The trigger or the cast: "daemon" for triggered and always-on Programs, "program" for casts. */
  kind: "program" | "daemon";
  /** Block ids from the activation down to the block that dealt the damage. */
  chain: string[];
  /** Place of that block in the Program's tree (root.do[0].onHit[1]). */
  path: string;
}

/** The lineage of a damage instance, or null for damage that no Program dealt (basic attacks, Drones, towers). */
export function lineageOf(inst: DamageInstance): Lineage | null {
  const x = inst.exec;
  if (!x || inst.node === undefined) return null;
  const node = x.prog.nodes[inst.node];
  return {
    seat: x.seat,
    programId: x.prog.id,
    execId: x.id,
    activationId: x.act.id,
    kind: x.kind,
    chain: node.chain.slice(),
    path: node.path,
  };
}
