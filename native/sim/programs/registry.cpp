// The block register: every building block of the vocabulary with its state. Implemented blocks are listed with
// their module; blocks of the survey that are not built yet are listed as planned, so that the register shows
// the whole vocabulary of tiers 1 and 2 and what is missing from it.
//
// A block is "done" only if test/blocks/*.test.ts has a resolver test and a price test that name it; the
// register test enforces that. "partial" blocks work for the parameters they declare and say what is missing.
#include "sim/programs/registry.h"

#include "sim/programs/blockMeta.h"
#include "sim/programs/blocks/act.h"
#include "sim/programs/blocks/blind.h"
#include "sim/programs/blocks/bounce.h"
#include "sim/programs/blocks/break.h"
#include "sim/programs/blocks/cc.h"
#include "sim/programs/blocks/chain.h"
#include "sim/programs/blocks/charm.h"
#include "sim/programs/blocks/cleanse.h"
#include "sim/programs/blocks/conditions.h"
#include "sim/programs/blocks/damageReduction.h"
#include "sim/programs/blocks/damageTaken.h"
#include "sim/programs/blocks/def.h"
#include "sim/programs/blocks/del.h"
#include "sim/programs/blocks/delArea.h"
#include "sim/programs/blocks/disarm.h"
#include "sim/programs/blocks/dmg.h"
#include "sim/programs/blocks/echo.h"
#include "sim/programs/blocks/evasion.h"
#include "sim/programs/blocks/fear.h"
#include "sim/programs/blocks/ground.h"
#include "sim/programs/blocks/healReduction.h"
#include "sim/programs/blocks/healthFloor.h"
#include "sim/programs/blocks/hit.h"
#include "sim/programs/blocks/interference.h"
#include "sim/programs/blocks/invulnerable.h"
#include "sim/programs/blocks/lifesteal.h"
#include "sim/programs/blocks/mob.h"
#include "sim/programs/blocks/mobility.h"
#include "sim/programs/blocks/obj.h"
#include "sim/programs/blocks/polymorph.h"
#include "sim/programs/blocks/projectileBlock.h"
#include "sim/programs/blocks/rch.h"
#include "sim/programs/blocks/signature.h"
#include "sim/programs/blocks/sleep.h"
#include "sim/programs/blocks/spellShield.h"
#include "sim/programs/blocks/split.h"
#include "sim/programs/blocks/stasis.h"
#include "sim/programs/blocks/stealth.h"
#include "sim/programs/blocks/stick.h"
#include "sim/programs/blocks/summons.h"
#include "sim/programs/blocks/suppress.h"
#include "sim/programs/blocks/taunt.h"
#include "sim/programs/blocks/terrain.h"
#include "sim/programs/blocks/tether.h"
#include "sim/programs/blocks/trg.h"
#include "sim/programs/blocks/triggers.h"
#include "sim/programs/blocks/untargetable.h"
#include "sim/programs/blocks/wld.h"
#include "sim/programs/types.h"

#include <tuple>

namespace cl::sim {

static base::Array<base::Ref<BlockSpec>> LIST();
static base::Array<std::tuple<std::string, double, std::string>> AS_PARAMETER();
static base::Array<std::tuple<std::string, double, std::string>> PLANNED();

static base::Array<base::Ref<BlockSpec>> LIST() {
  static thread_local const base::Array<base::Ref<BlockSpec>> value = {
      ccForcedAttack(),
      frmCopy(),
      neutralControl(),
      actActive(),
      actPassive(),
      actChannel(),
      actToggle(),
      actCharges(),
      actRecast(),
      actStage(),
      resCost(),
      rchTime(),
      rchHit(),
      rchLastHit(),
      rchTakedown(),
      rchDamageTaken(),
      rchDistance(),
      rchStill(),
      rchCover(),
      rchCatch(),
      delSelf(),
      delTargetEnemy(),
      delTargetAlly(),
      delLine(),
      delLineArea(),
      delCone(),
      delCircle(),
      delNova(),
      delAttack(),
      delDelay(),
      delGlobal(),
      delSplit(),
      delChain(),
      hitFirst(),
      hitPierce(),
      hitReturn(),
      hitBounce(),
      hitStick(),
      dmgDirect(),
      dmgDot(),
      dmgExecute(),
      dmgEcho(),
      ccSlow(),
      ccStun(),
      ccRoot(),
      ccAirborne(),
      ccSilence(),
      ccKnockback(),
      ccPull(),
      ccTaunt(),
      ccFear(),
      ccCharm(),
      ccBlind(),
      ccDisarm(),
      ccSleep(),
      ccSuppress(),
      ccGround(),
      ccTether(),
      ccPolymorph(),
      ccBreak(),
      ccTimeStop(),
      ccBanish(),
      defHeal(),
      defShield(),
      defLifesteal(),
      defSpellShield(),
      defCleanse(),
      defStasis(),
      defInvulnerable(),
      defUntargetable(),
      defDamageReduction(),
      defHealthFloor(),
      defEvasion(),
      defProjectileBlock(),
      defRevive(),
      defRewind(),
      stBuff(),
      stDebuff(),
      stBoost(),
      stVulnerable(),
      stHealReduction(),
      stSteal(),
      frmStance(),
      visReveal(),
      visStealth(),
      visCamouflage(),
      visTrueSight(),
      visDisguise(),
      visRemoteView(),
      mobDash(),
      mobBlink(),
      mobLeap(),
      mobHaste(),
      mobTeleport(),
      mobGrapple(),
      mobReturn(),
      mobSwap(),
      mobTerrainPass(),
      mobCarryAlly(),
      mobPortal(),
      trgOnAttackHit(),
      trgOnDamageTaken(),
      trgPeriodic(),
      trgOnKill(),
      trgOnDeath(),
      trgOnCast(),
      trgOnProgramHit(),
      trgLowHealth(),
      trgChance(),
      stkStack(),
      cdReduce(),
      cdReset(),
      cndHp(),
      cndTimeInState(),
      cndTargetStatus(),
      cndFacing(),
      cndIsolation(),
      cndLineOfSight(),
      cndDistance(),
      cndTerrain(),
      wldZone(),
      wldTrap(),
      wldSensor(),
      wldDecoy(),
      wldTurret(),
      wldPet(),
      wldClone(),
      wldWall(),
      wldEnclosure(),
      wldPickup(),
      wldSmoke(),
      terBrush(),
  };
  return value;
}

/** Every implemented block by id (with core-owned plain-word labels, counterplay, parameter labels, and slot labels attached). */
base::Record<base::Ref<BlockSpec>> BLOCKS() {
  static thread_local const base::Record<base::Ref<BlockSpec>> value = [] {
    const base::Record<base::Ref<BlockSpec>> blocks = {};
    for (const auto& spec : LIST()) {
      if (blocks.has(spec->id)) throw base::Error(base::cat("block ", spec->id, " is registered twice"));
      blocks.set(spec->id, attachBlockMeta(spec));
    }
    return blocks;
  }();
  return value;
}

/** Survey ids that exist as a parameter of another block instead of a block of their own. */
static base::Array<std::tuple<std::string, double, std::string>> AS_PARAMETER() {
  static thread_local const base::Array<std::tuple<std::string, double, std::string>> value = {
      {"dmg.pct_hp", 1, "dmg.direct and dmg.dot: pctOf, pct"},
      {"dmg.true", 1, "dmg.direct and dmg.dot: type override"},
      {"dmg.distance", 1, "amounts: perMetre; cc.stun: perMetre"},
      {"res.health_cost", 1, "res.cost: integrity"},
      {"trg.every_nth", 2, "trg.on_attack_hit: every"},
      {"hit.first_of_class", 2, "del.line: affects decides which classes stop a shot"},
      {"mob.dash_to_unit", 2, "mob.dash: toward target"},
      {"cc.fire_rate_slow", 3, "st.debuff: stat fireRate"},
      {"cd.reset_on_kill", 3, "act.charges with rch.takedown or rch.last_hit, count 1"},
      {"vis.reveal_area", 2, "vis.reveal inside an area delivery or a zone"},
      {"vis.reveal_target", 2, "vis.reveal inside a targeted delivery"},
  };
  return value;
}

/** Tier 2 blocks of the survey that are not built. Tier 3 is not listed block by block. */
static base::Array<std::tuple<std::string, double, std::string>> PLANNED() {
  static thread_local const base::Array<std::tuple<std::string, double, std::string>> value = {
      {"act.charge_up", 2, "holding the input grows range, speed or damage"},
      {"del.vector", 2, "two-point placement (walls, wires)"},
      {"del.beam", 2, "instant line or sustained beam"},
      {"hit.multi", 2, "several shots per cast, spread or volley"},
      {"cc.nearsight", 2, "vision reduced"},
      {"cc.throw", 2, "displaced unit becomes a collision source, with trg.displaced_collision"},
      {"wld.anchor", 2, "own object as origin or destination of other Programs"},
      {"frm.kit_swap", 2, "state that swaps the set of castable Programs"},
      {"frm.empower", 2, "state that upgrades other Programs"},
  };
  return value;
}

/** The register as a list: implemented blocks first in registration order, then parameters, then planned. */
base::Array<base::Ref<RegisterEntry>> blockRegister() {
  const base::Array<base::Ref<RegisterEntry>> out = {};
  for (const auto& spec : LIST()) {
    out.push(base::make<RegisterEntry>({.id = spec->id,
                                        .tier = spec->tier,
                                        .state = *base::enumFrom<RegisterState>(base::str(spec->status)),
                                        .note = spec->status == BlockStatus::partial ? spec->note.orElse("") : ""}));
  }
  for (const auto& [id, tier, note] : AS_PARAMETER()) {
    if (!BLOCKS().has(id)) out.push(base::make<RegisterEntry>({.id = id, .tier = tier, .state = RegisterState::parameter, .note = note}));
  }
  for (const auto& [id, tier, note] : PLANNED()) {
    out.push(base::make<RegisterEntry>({.id = id, .tier = tier, .state = RegisterState::planned, .note = note}));
  }
  return out;
}

}  // namespace cl::sim
