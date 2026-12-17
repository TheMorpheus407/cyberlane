// Match sound rules (pure: no Web Audio, no DOM, so tests run in Node).
// Sound IDs match art/audio/sfx/<group>/<id>.ogg 1:1. Re-exports VoicePool and VoiceDirector for callers/tests.
#pragma once

#include <string>

#include "base/base.h"
#include "client/audio/mixModel.h"
#include "client/audio/pool.h"
#include "client/audio/voiceDirector.h"

namespace cl::client {

CL_ENUM(SoundGroup, lane, structures, jungle, programs, combat, ui, ambience);

CL_ENUM(SoundInfoDuck, none, threat);

CL_ENUM(SoundInfoStatus, final, usable, open);

struct SoundInfo : PoolRule {
  SoundGroup group;
  /** Output bus: protected (never ducked), sfx (world combat), bed (loops/ambience), music (stingers). */
  AudioBus bus;
  /** Higher wins a place in the pool; >= 8 uses reserved threat/protected slots. */
  double priority;
  /** Linear gain trim on top of the file's loudness-class target. */
  double gain;
  /** Whether this sound triggers brief threat ducking on lower-priority buses. */
  SoundInfoDuck duck;
  /** Status in docs/audio/sound-list.md (all items rebuilt to final!). */
  SoundInfoStatus status;
};
CL_FIELDS_EXTENDS(SoundInfo, PoolRule, group, bus, priority, gain, duck, status);

/// Every effect in art/audio/sfx/<group>/*.ogg with its bus, pool cap, group cap, gap, and trim gain.
base::Record<base::Ref<SoundInfo>> SOUNDS();

/** Routing tier for threat-ranked crowd filtering (`own` = dry full-range, `crowd` = softened, `ambient` = recessed). */
CL_ENUM(MixTier, own, crowd, ambient);

/** Optional sidechain ducking trigger carried by an individual occurrence. */
CL_ENUM(ImpactDuck, none, threat, personal, heavy, program, incomingSkillshot, interrupt);

/** A sound to play: at a place on the map (x, y in metres) or unplaced for UI/global cues. */
struct SoundRequest {
  std::string id;
  base::Opt<double> x = base::none;
  base::Opt<double> y = base::none;
  /** Extra linear gain multiplier for this occurrence. */
  base::Opt<double> gain = base::none;
  /** Raises or lowers the priority of this occurrence (own Operative's actions). */
  base::Opt<double> boost = base::none;
  /** Optional target merge key so multiple simultaneous hits on one unit collapse cleanly. */
  base::Opt<std::string> targetKey = base::none;
  /** Override bus (e.g. own CC hit on protectedBus vs distant CC hit on sfxBus). */
  base::Opt<AudioBus> bus = base::none;
  /** Route local player's own ability casts through the duckable ownCast sub-bus so incoming skillshots cut through. */
  base::Opt<bool> ownCast = base::none;
  /** Route local incoming-damage cues through incomingBus so announcer, voice, and interrupt cues duck them cleanly. */
  base::Opt<bool> incoming = base::none;
  /** Optional Web Audio start delay in seconds (e.g. staggering arrival after departure). */
  base::Opt<double> delay = base::none;
  /** Optional playback rate multiplier (scales pitch/speed slightly for light vs heavy hits or round-robin drift). */
  base::Opt<double> rate = base::none;
  /** Subtle high-shelf filter tilt in dB (±1.5 dB) for round-robin organic timbre drift. */
  base::Opt<double> filterTiltDb = base::none;
  /** Threat-ranked mix tier for spectral recession of non-player crowd and drone noise. */
  base::Opt<MixTier> tier = base::none;
  /** Multiplier on computed stereo pan (0 = dead center for incoming damage, 0.25 = tight center for own hits). */
  base::Opt<double> panScale = base::none;
  /** Optional per-occurrence sidechain duck trigger (voice & music yield under own hits / incoming damage / heavy strikes / Programs). */
  base::Opt<ImpactDuck> duck = base::none;
};
CL_FIELDS(SoundRequest, id, x, y, gain, boost, targetKey, bus, ownCast, incoming, delay, rate, filterTiltDb, tier, panScale, duck);

CL_ENUM(UnitInfoKind, operative, drone, neutral, projectile, pickup, sensor, structure);

/** What the rules need to know about a unit when its event plays. */
struct UnitInfo {
  UnitInfoKind kind;
  std::string subtype;
  double x;
  double y;
  base::Opt<std::string> team = base::none;
  base::Opt<double> maxIntegrity = base::none;
  base::Opt<double> integrity = base::none;
};
CL_FIELDS(UnitInfo, kind, subtype, x, y, team, maxIntegrity, integrity);

CL_ENUM(CastMetaShape, line, cone, circle, nova, target, move, self);

struct CastMeta {
  CastMetaShape shape;
  base::Opt<bool> blink = base::none;
  bool ally;
  std::string look;
  base::Opt<bool> hasShield = base::none;
  base::Opt<bool> hasHeal = base::none;
  base::Opt<bool> recall = base::none;
};
CL_FIELDS(CastMeta, shape, blink, ally, look, hasShield, hasHeal, recall);

struct EventContext {
  /** The unit or structure behind a handle, as last drawn; null if unknown. */
  base::Fn<base::Null<base::Ref<UnitInfo>>(base::Null<double> id)> unit;
  double selfId;
  base::Opt<std::string> myTeam = base::none;
  /** Local Operative's current integrity share (0..1) so incoming damage shifts darker below 40%. */
  base::Opt<double> selfIntegrityRatio = base::none;
  /** Damage look of a seen Program cast or hit: kinetic, tech, override or none. */
  base::Fn<auto(base::Null<double> casterId, base::Null<std::string> program)->std::string> look;
  /** Optional detailed cast metadata (shape, blink, ally/enemy, shield/heal) for distinct Program audio. */
  base::Opt<base::Fn<base::Null<base::Ref<CastMeta>>(base::Null<double> casterId, base::Null<std::string> program)>> castMeta = base::none;
  /** Optional attacker range indicator for Operative melee vs ranged basic attack (default ranged). */
  base::Opt<base::Fn<bool(double attackerId, base::Opt<base::Null<double>> targetId)>> isMelee = base::none;
  /** Optional figure id behind an Operative handle, for per-figure release and impact cues. */
  base::Opt<base::Fn<base::Null<std::string>(base::Null<double> unitId)>> figureOf = base::none;
};
CL_FIELDS(EventContext, unit, selfId, myTeam, selfIntegrityRatio, look, castMeta, isMelee, figureOf);

/** Per-Operative attack release cue ids (level-matched to op_attack_ranged). */
base::Record<std::string> FIGURE_ATTACK_CUE();

/** Per-Operative material-matched impact cue ids. */
base::Record<std::string> FIGURE_HIT_CUE();

/** Release cue id for an Operative figure (primary take), or null if none is registered. */
base::Null<std::string> figureAttackCue(base::Opt<base::Null<std::string>> figure = base::none);

/** All 3 round-robin release cue ids for an Operative figure. */
base::Array<std::string> figureAttackVariants(base::Opt<base::Null<std::string>> figure = base::none);

/** Impact cue id for an Operative figure, or null if none is registered. */
base::Null<std::string> figureHitCue(base::Opt<base::Null<std::string>> figure = base::none);

struct OperativeAttackSoundsPos {
  base::Opt<double> x = base::none;
  base::Opt<double> y = base::none;
};
CL_FIELDS(OperativeAttackSoundsPos, x, y);

/** Sound requests for an Operative basic attack (ranged or melee), rotating 3 round-robin takes + subtle pitch/filter drift. */
base::Array<base::Ref<SoundRequest>> operativeAttackSounds(base::Opt<base::Null<std::string>> figure, bool melee, bool own,
                                                           base::Ref<OperativeAttackSoundsPos> pos);

/**
 * AudioDirector::everyEvent: an enemy Operative's basic attack, heard a little below the own (the browser gave it the
 * crowd's 0.44 of the own 1.08, on bus sfx, some 14 dB under the own). The own attack's requests, with the same
 * round-robin take, at the enemy's place and fully panned, priority without the own's boost:
 * - aimed at the own Operative: on bus protected like the own, 5 dB below its gains, no crowd tier;
 * - aimed at anything else: on bus sfx, tier crowd, 1 dB below the own gains (with bus sfx and the crowd's trim
 *   about 7 dB under the own at a quiet moment, more as a fight grows dense).
 */
base::Array<base::Ref<SoundRequest>> rivalAttackSounds(base::Opt<base::Null<std::string>> figure, bool melee, bool atSelf,
                                                       base::Ref<OperativeAttackSoundsPos> pos);

CL_ENUM(SoundEventTag, attack, damage, death, heal, lastHit, cast, pickup, purchase, structure);

struct SoundEventAttack {
  SoundEventTag type = SoundEventTag::attack;
  double attacker;
  base::Null<double> target;
};
CL_FIELDS(SoundEventAttack, type, attacker, target);
CL_TAG(SoundEventAttack, type);

struct SoundEventDamage {
  SoundEventTag type = SoundEventTag::damage;
  double target;
  base::Null<double> attacker;
  std::string damageType;
  std::string sourceKind;
  base::Opt<base::Null<std::string>> program = base::none;
  double amount;
  base::Opt<double> absorbed = base::none;
};
CL_FIELDS(SoundEventDamage, type, target, attacker, damageType, sourceKind, program, amount, absorbed);
CL_TAG(SoundEventDamage, type);

struct SoundEventDeath {
  SoundEventTag type = SoundEventTag::death;
  double entity;
};
CL_FIELDS(SoundEventDeath, type, entity);
CL_TAG(SoundEventDeath, type);

struct SoundEventHeal {
  SoundEventTag type = SoundEventTag::heal;
  double target;
  double amount;
};
CL_FIELDS(SoundEventHeal, type, target, amount);
CL_TAG(SoundEventHeal, type);

struct SoundEventLastHit {
  SoundEventTag type = SoundEventTag::lastHit;
  bool denied;
  double credits;
  base::Opt<base::Null<double>> target = base::none;
};
CL_FIELDS(SoundEventLastHit, type, denied, credits, target);
CL_TAG(SoundEventLastHit, type);

struct SoundEventCast {
  SoundEventTag type = SoundEventTag::cast;
  double caster;
  std::string program;
};
CL_FIELDS(SoundEventCast, type, caster, program);
CL_TAG(SoundEventCast, type);

struct SoundEventPickup {
  SoundEventTag type = SoundEventTag::pickup;
  double entity;
  std::string buff;
};
CL_FIELDS(SoundEventPickup, type, entity, buff);
CL_TAG(SoundEventPickup, type);

struct SoundEventPurchase {
  SoundEventTag type = SoundEventTag::purchase;
};
CL_FIELDS(SoundEventPurchase, type);
CL_TAG(SoundEventPurchase, type);

struct SoundEventStructure {
  SoundEventTag type = SoundEventTag::structure;
  double structure;
  std::string change;
};
CL_FIELDS(SoundEventStructure, type, structure, change);
CL_TAG(SoundEventStructure, type);

/** The view events this table answers. */
using SoundEvent = base::Union<SoundEventAttack, SoundEventDamage, SoundEventDeath, SoundEventHeal, SoundEventLastHit, SoundEventCast,
                               SoundEventPickup, SoundEventPurchase, SoundEventStructure>;

struct DefensiveFlagsOfNodes {
  std::string block;
};
CL_FIELDS(DefensiveFlagsOfNodes, block);

struct DefensiveFlagsOfResult {
  bool hasShield;
  bool hasHeal;
};
CL_FIELDS(DefensiveFlagsOfResult, hasShield, hasHeal);

/** Extracts shield/heal flags from compiled Program blocks (protocol 7 `def.*` plus legacy `st.*`). */
base::Ref<DefensiveFlagsOfResult> defensiveFlagsOf(base::Array<base::Ref<DefensiveFlagsOfNodes>> nodes);

/** Picks the best Program cast signature from shape + ally/enemy + defensive blocks, falling back to damage look. */
std::string castSoundOf(base::Null<base::Ref<CastMeta>> meta, std::string fallbackLook);

/** The sounds one view event makes at render time. */
base::Array<base::Ref<SoundRequest>> eventSounds(SoundEvent ev, base::Ref<EventContext> ctx);

/** The sound of a zone appearing or a telegraph landing, by the Program's look. */
std::string areaSound(std::string look);

}  // namespace cl::client
