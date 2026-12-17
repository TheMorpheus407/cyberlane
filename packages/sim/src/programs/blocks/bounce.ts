// Ricochet hit rule (hit.bounce): redirects a travelling shot to the nearest unhit unit within `bounceRange`.
// Counterplay: spread beyond `bounceRange`, duck behind a projectile barrier, or dodge the opening shot.
import type { BlockSpec } from "../types.ts";
import { blockable, extraTargets, metres } from "./common.ts";

/** Weighted sum of falloff^1 + ... + falloff^bounces. */
function bounceWeight(bounces: number, falloff: number): number {
  let sum = 0;
  let f = 1;
  for (let i = 1; i <= bounces; i++) {
    f *= falloff;
    sum += f;
  }
  return sum;
}

export const hitBounce: BlockSpec = {
  id: "hit.bounce",
  axis: "hit",
  tier: 2,
  category: "hit",
  status: "done",
  summary: "After hitting a unit, the shot ricochets toward the nearest unhit accepted unit within `bounceRange`, up to `bounces` times.",
  note: "Counterplay: stand outside `bounceRange` of teammates or Drones when the shot lands, intercept with `def.projectile_block`, or dodge the first shot. A bounce is launched at the unit it picked: it follows that unit, hits it alone and multiplies effects by `falloff`.",
  params: {
    bounces: { kind: "number", min: 1, max: 6, integer: true, def: 2, unit: "bounces", doc: "Extra targets the shot can ricochet to after the first hit." },
    bounceRange: metres(2, 12, "Search radius from each hit unit to the next target.", 5),
    falloff: { kind: "number", min: 0.3, max: 1, def: 0.85, unit: "", doc: "Multiplier applied to effects on each bounce." },
  },
  slots: {},
  value(pr, n) {
    const bounces = n.p.bounces as number;
    const range = n.p.bounceRange as number;
    const falloff = n.p.falloff as number;
    const first = blockable(pr, n) ? pr.k("blockedByDrones") : 1;
    const found = range / (range + pr.k("bounceRangeRef"));
    // Even in 1v1 a ricochet can bounce off a Drone onto an adjacent Operative, so extra bounces keep positive value.
    const extra = extraTargets(pr, pr.k("bounceExtra") * bounceWeight(bounces, falloff)) + pr.k("bounceDuelBonus") * bounceWeight(bounces, falloff);
    return first + extra * found;
  },
};
