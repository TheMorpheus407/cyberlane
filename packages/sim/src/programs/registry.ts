// The block register: every building block of the vocabulary with its state. Implemented blocks are listed with
// their module; blocks of the survey that are not built yet are listed as planned, so that the register shows
// the whole vocabulary of tiers 1 and 2 and what is missing from it.
//
// A block is "done" only if test/blocks/*.test.ts has a resolver test and a price test that name it; the
// register test enforces that. "partial" blocks work for the parameters they declare and say what is missing.
import { actActive, actChannel, actCharges, actPassive, actRecast, actStage, actToggle, resCost } from "./blocks/act.ts";
import { hitBounce } from "./blocks/bounce.ts";
import { ccAirborne, ccKnockback, ccPull, ccRoot, ccSilence, ccSlow, ccStun } from "./blocks/cc.ts";
import { ccBlind } from "./blocks/blind.ts";
import { ccBreak } from "./blocks/break.ts";
import { ccCharm } from "./blocks/charm.ts";
import { ccDisarm } from "./blocks/disarm.ts";
import { ccFear } from "./blocks/fear.ts";
import { ccGround } from "./blocks/ground.ts";
import { ccPolymorph } from "./blocks/polymorph.ts";
import { ccSleep } from "./blocks/sleep.ts";
import { ccSuppress } from "./blocks/suppress.ts";
import { ccTaunt } from "./blocks/taunt.ts";
import { ccTether } from "./blocks/tether.ts";
import { delChain } from "./blocks/chain.ts";
import { defCleanse } from "./blocks/cleanse.ts";
import { cndDistance, cndFacing, cndIsolation, cndLineOfSight, cndTargetStatus, cndTerrain } from "./blocks/conditions.ts";
import { defDamageReduction } from "./blocks/damageReduction.ts";
import { trgOnDamageTaken } from "./blocks/damageTaken.ts";
import { defHeal, defShield, stBuff, stDebuff, stVulnerable, visReveal } from "./blocks/def.ts";
import { delAttack, delCircle, delCone, delDelay, delGlobal, delLine, delLineArea, delNova, delSelf, delTargetAlly, delTargetEnemy } from "./blocks/del.ts";
import { dmgDirect, dmgDot, dmgExecute } from "./blocks/dmg.ts";
import { dmgEcho } from "./blocks/echo.ts";
import { defEvasion } from "./blocks/evasion.ts";
import { defHealthFloor } from "./blocks/healthFloor.ts";
import { stHealReduction } from "./blocks/healReduction.ts";
import { hitFirst, hitPierce, hitReturn } from "./blocks/hit.ts";
import { ccForcedAttack, frmCopy, neutralControl } from "./blocks/interference.ts";
import { defInvulnerable } from "./blocks/invulnerable.ts";
import { defLifesteal } from "./blocks/lifesteal.ts";
import { mobBlink, mobDash, mobHaste, mobLeap, mobTeleport } from "./blocks/mob.ts";
import { mobCarryAlly, mobGrapple, mobPortal, mobReturn, mobSwap, mobTerrainPass } from "./blocks/mobility.ts";
import { stBoost, wldSensor } from "./blocks/obj.ts";
import { defProjectileBlock } from "./blocks/projectileBlock.ts";
import { rchCatch, rchCover, rchDamageTaken, rchDistance, rchHit, rchLastHit, rchStill, rchTakedown, rchTime } from "./blocks/rch.ts";
import { defSpellShield } from "./blocks/spellShield.ts";
import { ccBanish, ccTimeStop, cdReset, defRevive, defRewind, frmStance, stSteal } from "./blocks/signature.ts";
import { delSplit } from "./blocks/split.ts";
import { defStasis } from "./blocks/stasis.ts";
import { visCamouflage, visDisguise, visRemoteView, visStealth, visTrueSight, wldDecoy } from "./blocks/stealth.ts";
import { hitStick } from "./blocks/stick.ts";
import { wldClone, wldPet, wldTurret } from "./blocks/summons.ts";
import { terBrush, wldEnclosure, wldPickup, wldSmoke, wldWall } from "./blocks/terrain.ts";
import { cdReduce, cndHp, cndTimeInState, stkStack, trgOnAttackHit, trgPeriodic } from "./blocks/trg.ts";
import { trgChance, trgLowHealth, trgOnCast, trgOnDeath, trgOnKill, trgOnProgramHit } from "./blocks/triggers.ts";
import { defUntargetable } from "./blocks/untargetable.ts";
import { wldTrap, wldZone } from "./blocks/wld.ts";
import { attachBlockMeta } from "./blockMeta.ts";
import type { BlockSpec } from "./types.ts";

const LIST: BlockSpec[] = [
  ccForcedAttack, frmCopy, neutralControl,
  actActive, actPassive, actChannel, actToggle, actCharges, actRecast, actStage, resCost,
  rchTime, rchHit, rchLastHit, rchTakedown, rchDamageTaken, rchDistance, rchStill, rchCover, rchCatch,
  delSelf, delTargetEnemy, delTargetAlly, delLine, delLineArea, delCone, delCircle, delNova, delAttack, delDelay, delGlobal, delSplit, delChain,
  hitFirst, hitPierce, hitReturn, hitBounce, hitStick,
  dmgDirect, dmgDot, dmgExecute, dmgEcho,
  ccSlow, ccStun, ccRoot, ccAirborne, ccSilence, ccKnockback, ccPull,
  ccTaunt, ccFear, ccCharm, ccBlind, ccDisarm, ccSleep, ccSuppress, ccGround, ccTether, ccPolymorph, ccBreak, ccTimeStop, ccBanish,
  defHeal, defShield, defLifesteal, defSpellShield, defCleanse, defStasis, defInvulnerable, defUntargetable, defDamageReduction, defHealthFloor, defEvasion, defProjectileBlock, defRevive, defRewind,
  stBuff, stDebuff, stBoost, stVulnerable, stHealReduction, stSteal, frmStance, visReveal, visStealth, visCamouflage, visTrueSight, visDisguise, visRemoteView,
  mobDash, mobBlink, mobLeap, mobHaste, mobTeleport, mobGrapple, mobReturn, mobSwap, mobTerrainPass, mobCarryAlly, mobPortal,
  trgOnAttackHit, trgOnDamageTaken, trgPeriodic, trgOnKill, trgOnDeath, trgOnCast, trgOnProgramHit, trgLowHealth, trgChance,
  stkStack, cdReduce, cdReset, cndHp, cndTimeInState, cndTargetStatus, cndFacing, cndIsolation, cndLineOfSight, cndDistance, cndTerrain,
  wldZone, wldTrap, wldSensor, wldDecoy, wldTurret, wldPet, wldClone, wldWall, wldEnclosure, wldPickup, wldSmoke, terBrush,
];

/** Every implemented block by id (with core-owned plain-word labels, counterplay, parameter labels, and slot labels attached). */
export const BLOCKS: Record<string, BlockSpec> = {};
for (const spec of LIST) {
  if (BLOCKS[spec.id]) throw new Error(`block ${spec.id} is registered twice`);
  BLOCKS[spec.id] = attachBlockMeta(spec);
}

export type RegisterState = "done" | "partial" | "parameter" | "planned";

export interface RegisterEntry {
  id: string;
  tier: 1 | 2 | 3;
  state: RegisterState;
  /** For "parameter": the block and parameter that cover it. For "partial" and "planned": what is missing. */
  note: string;
}

/** Survey ids that exist as a parameter of another block instead of a block of their own. */
const AS_PARAMETER: [string, 1 | 2 | 3, string][] = [
  ["dmg.pct_hp", 1, "dmg.direct and dmg.dot: pctOf, pct"],
  ["dmg.true", 1, "dmg.direct and dmg.dot: type override"],
  ["dmg.distance", 1, "amounts: perMetre; cc.stun: perMetre"],
  ["res.health_cost", 1, "res.cost: integrity"],
  ["trg.every_nth", 2, "trg.on_attack_hit: every"],
  ["hit.first_of_class", 2, "del.line: affects decides which classes stop a shot"],
  ["mob.dash_to_unit", 2, "mob.dash: toward target"],
  ["cc.fire_rate_slow", 3, "st.debuff: stat fireRate"],
  ["cd.reset_on_kill", 3, "act.charges with rch.takedown or rch.last_hit, count 1"],
  ["vis.reveal_area", 2, "vis.reveal inside an area delivery or a zone"],
  ["vis.reveal_target", 2, "vis.reveal inside a targeted delivery"],
];

/** Tier 2 blocks of the survey that are not built. Tier 3 is not listed block by block. */
const PLANNED: [string, 2, string][] = [
  ["act.charge_up", 2, "holding the input grows range, speed or damage"],
  ["del.vector", 2, "two-point placement (walls, wires)"],
  ["del.beam", 2, "instant line or sustained beam"],
  ["hit.multi", 2, "several shots per cast, spread or volley"],
  ["cc.nearsight", 2, "vision reduced"],
  ["cc.throw", 2, "displaced unit becomes a collision source, with trg.displaced_collision"],
  ["wld.anchor", 2, "own object as origin or destination of other Programs"],
  ["frm.kit_swap", 2, "state that swaps the set of castable Programs"],
  ["frm.empower", 2, "state that upgrades other Programs"],
];

/** The register as a list: implemented blocks first in registration order, then parameters, then planned. */
export function blockRegister(): RegisterEntry[] {
  const out: RegisterEntry[] = [];
  for (const spec of LIST) out.push({ id: spec.id, tier: spec.tier, state: spec.status, note: spec.status === "partial" ? (spec.note ?? "") : "" });
  for (const [id, tier, note] of AS_PARAMETER) {
    if (!BLOCKS[id]) out.push({ id, tier, state: "parameter", note });
  }
  for (const [id, tier, note] of PLANNED) out.push({ id, tier, state: "planned", note });
  return out;
}
