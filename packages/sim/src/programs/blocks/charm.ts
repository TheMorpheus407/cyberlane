// Charm (cc.charm): forces the target to walk toward the caster at reduced speed, unable to attack or cast.
import type { BlockSpec } from "../types.ts";
import { makeForcedControlBlock } from "./common.ts";

export const ccCharm: BlockSpec = makeForcedControlBlock({
  id: "cc.charm",
  status: "charm",
  coeff: "charmPerSecond",
  summary: "Forces the target to walk toward the caster while slowed, unable to attack or cast Programs.",
  note: "Subject to control fatigue and Control resilience; works on camp monsters (within camp leash, capped at 2 s) and the marching Wrecker mech (capped at 2 s); pit Wrecker and Relay are excluded. Counterplay: cleanse, spell shield, and Control resilience cut or negate it; body-blocking or dodging the delivery prevents the pull-in.",
  slowDoc: "Movement speed reduction while walking toward the caster.",
  slowDef: 0.35,
  lockMul: 1,
  holdMul: 1,
});
