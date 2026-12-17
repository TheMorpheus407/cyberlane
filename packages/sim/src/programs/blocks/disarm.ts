// Disarm (cc.disarm): prevents the target from launching basic attacks for a duration.
import type { BlockSpec } from "../types.ts";
import { makeAttackLockBlock } from "./common.ts";

export const ccDisarm: BlockSpec = makeAttackLockBlock({
  id: "cc.disarm",
  status: "disarm",
  coeff: "disarmPerSecond",
  summary: "Prevents the target from launching basic attacks for a duration; movement and Program casts remain available.",
  note: "Reduced by Control resilience. Counterplay: Programs still cast normally, and cleanse or spell shield answers it.",
});
