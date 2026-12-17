// Fear (cc.fear): forces the target to flee away from the caster at reduced speed, unable to attack or cast.
import type { BlockSpec } from "../types.ts";
import { makeForcedControlBlock } from "./common.ts";

export const ccFear: BlockSpec = makeForcedControlBlock({
  id: "cc.fear",
  status: "fear",
  coeff: "fearPerSecond",
  summary: "Forces the target to flee directly away from the caster while slowed, unable to attack or cast Programs.",
  note: "Subject to control fatigue and Control resilience; works on camp monsters (within camp leash, capped at 2 s) and the marching Wrecker mech (capped at 2 s); pit Wrecker and Relay are excluded. Counterplay: fleeing away can create space for the victim if mispositioned; cleanse, Control resilience, and spell shield counter it.",
  slowDoc: "Movement speed reduction while fleeing.",
  slowDef: 0.3,
  lockMul: 0.85,
  holdMul: 0.9,
});
