// Blind (cc.blind): causes the target's basic attacks to miss for a duration.
import type { BlockSpec } from "../types.ts";
import { makeAttackLockBlock } from "./common.ts";

export const ccBlind: BlockSpec = makeAttackLockBlock({
  id: "cc.blind",
  status: "blind",
  coeff: "blindPerSecond",
  summary: "Causes the target's basic attacks to miss, dealing zero damage and triggering no on-hit Daemons.",
  note: "Reduced by Control resilience. Counterplay: Programs and active abilities still land normally during a blind, and cleanse removes it.",
});
