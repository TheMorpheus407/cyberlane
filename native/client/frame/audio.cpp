// The match's sound as decisions, without an audio engine: the reference of native/client/frame/audio.
// What packages/client/src/audio/matchBridge.ts decides from views, events, structures and objectives, and the
// part of packages/client/src/audio/engine.ts that docs/unreal/modules/audio/sheet.md and native/client/view/audio.h
// give to the logic: the voice pool's admission and stealing (pool.ts), the bus and sub-bus of a sound, the duck
// states with their durations folded into the bus gains (mixModel.ts), the announcer's queue and the one speech
// channel (announcerModel.ts, speechChannel.ts, voiceDirector.ts), the music's mode, intensity, low-pass, bass carve
// and end stinger (musicDirector.ts and the numbers of musicPlayer.ts), subtitles, threat badges and edge cues
// (cuesModel.ts). Where the bridge called the engine, the decision is recorded in the lists `frame` hands out.
//
// Not here, because it needs real playback: starting and stopping sources, filters, buffers, the pan and the
// distance gain of a positional sound (the audio module spatialises with its own listener; this file spatialises
// only where a decision hangs on the result: a sound at or below gain 0.01 is not started, another figure's line
// below 0.22 is not said), the bar grid and the crossfades of the stems, loading and the preload tiers (every file
// counts as loaded and the audio as unlocked).
//
// Time comes in as `now` in milliseconds, the first argument of every method; inside it is seconds, as the audio
// context's clock was. The browser's timers (a delayed announcer call, the Wrecker's fallback call, a follow-up
// file, the winner's line) are a list here; what is due runs at the start of the next call of any method, with
// that call's time.
//
// What only the audio module knows comes back through `speechStarted`, `speechEnded` and `voiceDropped` (the seam's
// intents of the same names). A file's length is asked from `lengthOf` (seconds, 0 = unknown): the ids are the
// sound id, the figure's line id, and "ann:<voice>/<file>" for the announcer. A sound of unknown length holds its
// voice of the pool until `voiceDropped` names it.
#include "client/frame/audio.h"

#include "base/inexact.h"
#include "client/audio/matchEnd.h"
#include "sim/types.h"

namespace cl::client {

static double gainToDb(double gain);

/** Effects at once: 20 routine and 4 reserved for threats (engine.ts POOL_SIZE and the pool's reserve). */
constexpr double POOL_SIZE = 24;
constexpr double POOL_RESERVED = 4;
/** The least time between two lines of other figures (engine.ts, `new VoiceDirector(6.5)`). */
constexpr double VOICE_CADENCE = 6.5;
/** A sound of unknown length holds its voice until the audio module reports it gone. */
constexpr double HELD = base::Infinity;
/** AudioDirector::everyEvent: below this distance gain (beyond about 24 m) a place counts as out of earshot. */
constexpr double OUT_OF_EARSHOT = 0.25;
constexpr double STRUCTURE_WARNING_MS = 20000;
/** The Wrecker's death clip (art/models/units_table.json, "Wrecker mech": 2.0 s), which units.ts timed its landing from. */
constexpr double WRECKER_DEATH_CLIP_MS = 2000;
/**
 * AudioDirector::everyEvent: the announcer's call follows an objective's cue (the Relay opening or contested, the
 * Wrecker in its pit) after this long, as the Relay's capture always did.
 */
constexpr double RELAY_CALL_DELAY = 0.24;
/** AudioDirector::everyEvent: "You're out" follows the own death's sound after this long (a Node's call waits 0.34 s). */
constexpr double OWN_DEATH_CALL_DELAY = 0.30;

namespace {
struct NearLoop {
  double x;
  double y;
  double d;
};
CL_FIELDS(NearLoop, x, y, d);
}  // namespace

static double gainToDb(double gain) {
  return 20 * base::inexact::log10(gain);
}

/** matchBridge.ts constructor (the preload of matchBridge.ts preloadMatch is the audio module's). */
AudioDirector::AudioDirector(base::Ref<protocol::MatchStart> match, base::Ref<AudioSettings> settings,
                             base::Fn<base::Null<base::Ref<ProgramInfo>>(double, base::Null<std::string>)> infoOf,
                             base::Fn<double(base::Null<double>)> seatOfEntity,
                             base::Fn<base::Opt<base::Ref<AudioDirectorLastPosResult>>(double)> lastPos,
                             base::Opt<base::Fn<double(std::string)>> lengthOf)
    : match(match),
      settings(settings),
      infoOf(infoOf),
      seatOfEntity(seatOfEntity),
      lastPos(lastPos),
      lengthOf(lengthOf.orElse([](std::string) { return 0.; })),
      multiLane(match->map->lanes.length() > 1),
      pool(base::create<VoicePool>(POOL_SIZE, POOL_RESERVED)),
      voices(base::create<VoiceDirector>(VOICE_CADENCE)) {
  this->announcer->reset();
  this->voices->reset();
  this->music(MusicTrack::match);
}

/** matchBridge.ts submittedFrame: a contact's sound starts two presented frames after its event. */
void AudioDirector::submittedFrame(double now) {
  this->runTimers(now);
  const auto t = now / 1000;
  for (const auto& sound : this->presentingSounds) this->play(sound, t);
  this->presentingSounds.setLength(0);
  const auto empty = this->presentingSounds;
  this->presentingSounds = this->submittedSounds;
  this->submittedSounds = this->contactSounds;
  this->contactSounds = empty;
}

/** matchBridge.ts onOwnAttack. */
void AudioDirector::onOwnAttack(double now, double x, double y, double attackRange, base::Null<double> targetId, base::Opt<bool> meleeOverride) {
  this->runTimers(now);
  const auto t = now / 1000;
  const auto melee = meleeOverride.orElse(attackRange <= 3.0);
  const auto member = this->match->roster.get(this->match->seat);
  const base::Null<std::string> myFig = member ? base::Null<std::string>(base::str(member->figure)) : base::none;
  for (const auto& r : operativeAttackSounds(myFig, melee, true, base::make<OperativeAttackSoundsPos>({.x = x, .y = y}))) this->play(r, t);
  if (targetId != base::none && this->isEnemyOperative(*targetId)) this->say(this->match->seat, VoiceOccasion::beforeHit, t);
}

/** matchBridge.ts onOwnCast. */
void AudioDirector::onOwnCast(double now, base::Ref<ProgramInfo> info, double x, double y, base::Null<double> targetId) {
  this->runTimers(now);
  const auto t = now / 1000;
  // Recall / Uplink channels are scored by the dedicated rising channel loop, break, depart, and arrive cues.
  if (info->recall) return;
  const auto meta = this->programMeta(info, true);
  this->play(base::make<SoundRequest>({.id = castSoundOf(meta, base::str(info->look)),
                                       .x = x,
                                       .y = y,
                                       .gain = 1.08,
                                       .boost = 4,
                                       .bus = AudioBus::protected_,
                                       .ownCast = true,
                                       .tier = MixTier::own,
                                       .panScale = 0.25,
                                       .duck = ImpactDuck::program}),
             t);
  const auto member = this->match->roster.get(this->match->seat);
  const auto figCue = figureAttackCue(member ? base::Opt<base::Null<std::string>>(base::str(member->figure)) : base::none);
  if (figCue.has() && !figCue->empty())
    this->play(
        base::make<SoundRequest>({.id = *figCue, .x = x, .y = y, .gain = 0.24, .boost = 1, .ownCast = true, .tier = MixTier::own, .panScale = 0.25}),
        t);
  if (targetId != base::none && this->isEnemyOperative(*targetId)) this->say(this->match->seat, VoiceOccasion::beforeHit, t);
}

/** matchBridge.ts onWreckerLanding. */
void AudioDirector::onWreckerLanding(double now, double x, double y) {
  this->runTimers(now);
  const auto t = now / 1000;
  this->play(base::make<SoundRequest>({.id = "wrecker_ground_impact",
                                       .x = x,
                                       .y = y,
                                       .boost = 4,
                                       .bus = AudioBus::protected_,
                                       // everyEvent: on the incoming sub-bus, so that "Wrecker joins you", 0.42 s on, is not under the impact's
                                       // tail (measured in the engine's mix: 3 dB under it).
                                       .incoming = this->everyEvent ? base::Opt<bool>(true) : base::none,
                                       .tier = MixTier::own,
                                       .duck = ImpactDuck::threat}),
             t);
  const auto pending = this->pendingWreckerAnn;
  if (pending) {
    this->clearTimer(pending->fallbackTimer);
    this->pendingWreckerAnn = base::none;
    this->announce(now, *base::enumFrom<AnnouncerEvent>(base::str(pending->event)),
                   pending->lane.has() ? base::enumFrom<AnnounceLane>(base::str(*pending->lane)) : base::none, base::none, 0.42);
  }
}

/** matchBridge.ts onWreckerDespawn. */
void AudioDirector::onWreckerDespawn(double now, double x, double y) {
  this->runTimers(now);
  this->play(base::make<SoundRequest>({.id = "wrecker_despawn", .x = x, .y = y, .tier = MixTier::own}), now / 1000);
}

/** matchBridge.ts syncUplink. */
void AudioDirector::syncUplink(double now, base::Array<base::Ref<ActiveUplinkChannel>> channels,
                               base::Array<base::Ref<UplinkTransition>> transitions) {
  this->runTimers(now);
  const auto t = now / 1000;
  base::Null<base::Ref<ActiveUplinkChannel>> lead = base::none;
  double leadDist = base::Infinity;
  for (const auto& ch : channels) {
    if (!ch->active) continue;
    if (ch->own) {
      lead = ch;
      break;
    }
    const auto d = base::inexact::hypot(ch->x - this->listenX, ch->y - this->listenY);
    if (d < leadDist) {
      lead = ch;
      leadDist = d;
    }
  }
  if (lead) {
    const auto p = lead->progress;
    this->setMusicContext(lead->own, base::none, base::none);
    this->loop("uplink_channel_loop", base::make<Place>({.x = lead->x, .y = lead->y}), 0.86 + 0.68 * p, lead->own ? 0.84 + 0.36 * p : 0.62 + 0.28 * p,
               0.035, lead->own);
  } else {
    this->setMusicContext(false, base::none, base::none);
    this->loop("uplink_channel_loop", base::none, base::none, 1, 0.03, false);
  }

  for (const auto& tr : transitions) {
    if (tr->kind == UplinkTransitionKind::break_) {
      if (tr->own)
        this->play(
            base::make<SoundRequest>({.id = "uplink_break", .gain = 1.08, .boost = 5, .bus = AudioBus::protected_, .duck = ImpactDuck::interrupt}),
            t);
      else
        this->play(base::make<SoundRequest>(
                       {.id = "uplink_break", .x = tr->x, .y = tr->y, .gain = 0.82, .boost = 1, .bus = AudioBus::sfx, .duck = ImpactDuck::none}),
                   t);
    } else if (tr->kind == UplinkTransitionKind::depart) {
      if (tr->own)
        this->play(base::make<SoundRequest>({.id = "uplink_depart", .gain = 1.0, .boost = 3, .bus = AudioBus::protected_}), t);
      else
        this->play(base::make<SoundRequest>({.id = "uplink_depart", .x = tr->x, .y = tr->y, .gain = 0.88, .boost = 1, .bus = AudioBus::sfx}), t);
    } else if (tr->kind == UplinkTransitionKind::arrive) {
      // Stagger arrival slightly behind departure so the pull-up snap and base-pad touchdown read as a crisp 1-2 beat.
      if (tr->own)
        this->play(base::make<SoundRequest>({.id = "uplink_arrive", .gain = 1.0, .boost = 3, .bus = AudioBus::protected_, .delay = 0.14}), t);
      else
        this->play(
            base::make<SoundRequest>({.id = "uplink_arrive", .x = tr->x, .y = tr->y, .gain = 0.78, .boost = 0, .bus = AudioBus::sfx, .delay = 0.10}),
            t);
      if (tr->own && !this->endSounded) {
        this->fightTimes.setLength(0);
        this->musicDir->resetToBase(t);
        this->setMusicIntensity(MatchMusicIntensity::base_);
        this->setMusicContext(base::none, true, false);
      }
    }
  }
}

/** matchBridge.ts onShopEvent. */
void AudioDirector::onShopEvent(double now, OnShopEventKind kind) {
  this->runTimers(now);
  const auto t = now / 1000;
  if (kind == OnShopEventKind::purchase) {
    this->play(base::make<SoundRequest>({.id = "ui_purchase"}), t);
    this->say(this->match->seat, VoiceOccasion::buying, t);
  } else if (kind == OnShopEventKind::quote_ok) {
    this->play(base::make<SoundRequest>({.id = "ui_quote"}), t);
  } else {
    this->play(base::make<SoundRequest>({.id = "ui_insufficient"}), t);
  }
}

/** matchBridge.ts onOwnRespawn. */
void AudioDirector::onOwnRespawn(double now) {
  this->runTimers(now);
  const auto t = now / 1000;
  this->lowIntegritySaid = false;
  this->fightTimes.setLength(0);
  if (!this->endSounded) {
    this->musicDir->resetToBase(t);
    this->setMusicIntensity(MatchMusicIntensity::base_);
    this->setMusicContext(base::none, true, false);
  }
  this->play(base::make<SoundRequest>({.id = "op_respawn"}), t);
}

/** matchBridge.ts onView. */
void AudioDirector::onView(double now, base::Ref<sim::PlayerView> view) {
  this->runTimers(now);
  const auto t = now / 1000;
  this->latestView = view;
  for (const auto& e : view->entities) {
    this->unitInfo.set(e->id, base::make<UnitInfo>({.kind = *base::enumFrom<UnitInfoKind>(base::str(e->kind)),
                                                    .subtype = e->subtype,
                                                    .x = e->x,
                                                    .y = e->y,
                                                    .team = base::str(e->team),
                                                    .maxIntegrity = e->maxIntegrity,
                                                    .integrity = e->integrity}));
  }
  for (const auto& st : view->structures) {
    this->unitInfo.set(st->id, base::make<UnitInfo>({.kind = UnitInfoKind::structure,
                                                     .subtype = st->kind,
                                                     .x = st->x,
                                                     .y = st->y,
                                                     .team = base::str(st->team),
                                                     .maxIntegrity = st->maxIntegrity,
                                                     .integrity = st->integrity}));
  }
  if (this->unitInfo.size() > 600) this->unitInfo.del(*this->unitInfo.keys().begin());

  bool horn = false;
  if (!this->hornPlayed && this->matchSeen) {
    this->hornPlayed = true;
    this->startAt = t;
    horn = true;
  }

  for (const auto& ev : view->events) {
    if (const auto hit = ev.tryAs<sim::ViewEventLastHit>()) {
      this->play(base::make<SoundRequest>({.id = hit->denied ? "confirm_deny" : "confirm_lasthit"}), t);
    } else if (const auto wave = ev.tryAs<sim::ViewEventWave>(); wave && wave->wave == 1) {
      this->announce(now, AnnouncerEvent::first_wave, base::none, base::none, 0);
    }
  }
  // The browser plays the horn when its file is there, which is after the rest of this function (a promise's turn).
  if (horn) this->stinger("match_start_horn", t);
}

/** matchBridge.ts onKill. */
void AudioDirector::onKill(double now, base::Ref<sim::ViewEventKill> ev, sim::TeamName myTeam) {
  this->runTimers(now);
  const auto t = now / 1000;
  const auto me = this->match->seat;
  if (ev->killerSeat == me)
    this->play(base::make<SoundRequest>({.id = "confirm_kill"}), t);
  else if (ev->assistSeats.includes(me))
    this->play(base::make<SoundRequest>({.id = "confirm_assist"}), t);

  const auto teamOf = [this](double s) -> base::Opt<std::string> {
    const auto member = match->roster.get(s);
    if (member) return base::str(member->team);
    return base::none;
  };
  const auto calls = this->streaks->onKill(t, ev->killerSeat, ev->victimSeat, me, base::str(myTeam), teamOf);
  // everyEvent: "You're out" lets the own death's sound (op_death_self) set in first.
  for (const auto& c : calls)
    this->announce(now, c, base::none, base::none, this->everyEvent && c == AnnouncerEvent::death_you ? OWN_DEATH_CALL_DELAY : 0);

  // The figures' lines wait in the speech channel behind the announcer's call on the same kill.
  const auto lines = killLines(ev->killerSeat, ev->victimSeat, me, teamOf, this->settings->moreLines);
  for (const auto& l : lines) this->say(l->seat, l->occasion, t);
}

/** matchBridge.ts onEvent. */
base::Opt<base::Ref<sim::StructureView>> AudioDirector::onEvent(double now, sim::ViewEvent ev, double selfId, sim::TeamName myTeam,
                                                                bool shownAlready) {
  this->runTimers(now);
  const auto t = now / 1000;
  if (const auto objective = ev.tryAs<sim::ViewEventObjective>()) this->handleObjective(now, *objective, myTeam);
  const base::Null<base::Ref<sim::SelfView>> selfView = latestView ? latestView->self : base::Ref<sim::SelfView>{};
  const auto selfIntegrityRatio = selfView && selfView->maxIntegrity > 0 ? selfView->integrity / selfView->maxIntegrity : 1;
  const auto ctx = base::make<EventContext>({
      .unit = [this](base::Null<double> id) -> base::Null<base::Ref<UnitInfo>> {
        if (!id.has()) return base::none;
        const auto info = unitInfo.get(*id);
        const auto p = lastPos(*id);
        if (!info) return base::none;
        if (!p) return info;
        return base::make<UnitInfo>({.kind = info->kind,
                                     .subtype = info->subtype,
                                     .x = p->x,
                                     .y = p->y,
                                     .team = info->team,
                                     .maxIntegrity = p->maxIntegrity.has() ? p->maxIntegrity : info->maxIntegrity,
                                     .integrity = info->integrity});
      },
      .selfId = selfId,
      .myTeam = base::str(myTeam),
      .selfIntegrityRatio = selfIntegrityRatio,
      .look = [this](base::Null<double> caster, base::Null<std::string> program) { return lookOf(caster, program); },
      .castMeta = [this, myTeam](base::Null<double> caster, base::Null<std::string> program) { return castMetaOf(caster, program, myTeam); },
      .isMelee =
          [this, selfId](double attackerId, base::Opt<base::Null<double>> targetId) {
            if (targetId.has() && targetId->has()) {
              auto a = lastPos(attackerId);
              if (!a) {
                const auto u = unitInfo.get(attackerId);
                if (u) a = base::make<AudioDirectorLastPosResult>({.x = u->x, .y = u->y});
              }
              auto b = lastPos(**targetId);
              if (!b) {
                const auto u = unitInfo.get(**targetId);
                if (u) b = base::make<AudioDirectorLastPosResult>({.x = u->x, .y = u->y});
              }
              if (a && b && base::inexact::hypot(b->x - a->x, b->y - a->y) <= 2.3) return true;
            }
            return attackerId == selfId && (latestView ? latestView->self->attackRange : 5) <= 3.0;
          },
      .figureOf = [this](base::Null<double> unitId) -> base::Null<std::string> {
        const auto seat = seatOfEntity(unitId);
        if (seat >= 0) {
          const auto member = match->roster.get(seat);
          if (member) return base::str(member->figure);
        }
        return base::none;
      },
  });

  if (CL_GET(ev, type) == sim::ViewEventTag::attack || CL_GET(ev, type) == sim::ViewEventTag::damage ||
      CL_GET(ev, type) == sim::ViewEventTag::death || CL_GET(ev, type) == sim::ViewEventTag::heal || CL_GET(ev, type) == sim::ViewEventTag::cast ||
      CL_GET(ev, type) == sim::ViewEventTag::pickup || CL_GET(ev, type) == sim::ViewEventTag::structure) {
    if (shownAlready && (CL_GET(ev, type) == sim::ViewEventTag::attack || CL_GET(ev, type) == sim::ViewEventTag::cast)) return base::none;
    // everyEvent: an enemy Operative's basic attack is heard a little below the own (rivalAttackSounds).
    base::Null<base::Ref<UnitInfo>> rival = base::none;
    const auto attack = ev.tryAs<sim::ViewEventAttack>();
    if (attack && this->everyEvent && attack->attacker != selfId) {
      const auto a = ctx->unit(attack->attacker);
      if (a && a->kind == UnitInfoKind::operative && a->team.has() && a->team != base::str(myTeam)) rival = a;
    }
    const auto requests = rival ? rivalAttackSounds((*ctx->figureOf)(attack->attacker), (*ctx->isMelee)(attack->attacker, attack->target),
                                                    attack->target.has() && *attack->target == selfId,
                                                    base::make<OperativeAttackSoundsPos>({.x = rival->x, .y = rival->y}))
                                : eventSounds(base::castJson<SoundEvent>(base::toJson(ev)), ctx);
    for (const auto& r : requests) {
      if (CL_GET(ev, type) == sim::ViewEventTag::damage) {
        this->contactSounds.push(r);
      } else if (this->everyEvent && r->id == "op_death_ally" && ev.is<sim::ViewEventDeath>() && ev.as<sim::ViewEventDeath>()->entity == selfId) {
        // The own death is heard from inside the suit, without a place, and steps back under "You're out".
        this->play(base::make<SoundRequest>(
                       {.id = "op_death_self", .boost = 3, .bus = AudioBus::protected_, .incoming = true, .tier = MixTier::own, .panScale = 0}),
                   t);
      } else if (this->everyEvent && (r->id == "gate_online" || r->id == "core_destroyed") && r->x.has() && r->y.has() &&
                 this->heardAt(*r->x, *r->y) < OUT_OF_EARSHOT) {
        // A Gate back online and the Core's fall concern the whole map: out of earshot they sound without a place.
        // As news (on the incoming sub-bus), under the announcer's call that follows.
        this->play(base::make<SoundRequest>(
                       {.id = r->id, .gain = r->id == "core_destroyed" ? 0.9 : 0.6, .bus = AudioBus::protected_, .incoming = true, .panScale = 0}),
                   t);
      } else {
        this->play(r, t);
      }
    }
    if (const auto death = ev.tryAs<sim::ViewEventDeath>(); death && this->everyEvent) {
      // units.ts drop: the Wrecker's body (in its pit or as a mech) lands at 0.68 of its death clip, and the one of
      // the pit powers down when its corpse has faded (0.72 of the clip held, 0.65 s of fading).
      const auto u = ctx->unit(death->entity);
      if (u && u->subtype == "wrecker" && (u->kind == UnitInfoKind::neutral || u->kind == UnitInfoKind::drone)) {
        this->setTimer(now + WRECKER_DEATH_CLIP_MS * 0.68, TimerKind::wreckerLanding, u->x, u->y);
        if (u->kind == UnitInfoKind::neutral) this->setTimer(now + WRECKER_DEATH_CLIP_MS * 0.72 + 650, TimerKind::wreckerDespawn, u->x, u->y);
      }
    }
  }

  if (const auto attack = ev.tryAs<sim::ViewEventAttack>()) {
    const auto a = this->unitInfo.get(attack->attacker);
    if (a && a->kind == UnitInfoKind::neutral && a->subtype == "hounds")
      this->play(base::make<SoundRequest>({.id = "hound_growl", .x = a->x, .y = a->y}), t);
    if (a && a->kind == UnitInfoKind::neutral && a->subtype == "vendor")
      this->play(base::make<SoundRequest>({.id = "vendor_rattle", .x = a->x, .y = a->y}), t);
  }

  if (const auto damage = ev.tryAs<sim::ViewEventDamage>()) {
    const auto target = this->unitInfo.get(damage->target);
    const auto attacker = damage->attacker != base::none ? this->unitInfo.get(*damage->attacker) : base::none;
    if (target && target->kind == UnitInfoKind::operative && attacker && attacker->kind == UnitInfoKind::operative) {
      this->fightTimes.push(t);
    }
    if (target && target->kind == UnitInfoKind::structure &&
        (target->subtype == "outer" || target->subtype == "middle" || target->subtype == "gate")) {
      this->lastStructureFightAt = t;
      if (everyEvent && target->team == base::str(myTeam) && now >= nextStructureWarningMs.get(damage->target).orElse(-base::Infinity) &&
          heardAt(target->x, target->y) < OUT_OF_EARSHOT && latestView) {
        const auto st = latestView->structures.find([&](base::Ref<sim::StructureView> s) { return s->id == damage->target; });
        if (st) {
          nextStructureWarningMs.set(st->id, now + STRUCTURE_WARNING_MS);
          cues->pushEdgeCue(t, base::make<PushEdgeCueSource>({.x = st->x, .y = st->y}), listenX, listenY,
                            st->kind == "gate" ? "GATE UNDER FIRE" : "NODE UNDER FIRE", EdgeCueSeverity::danger, 2.2);
          // Keep the sample's gap and voice cap independent for simultaneous attacks and the Core's own alarm.
          play(base::make<SoundRequest>({.id = "core_alarm", .incoming = true, .panScale = 0}), t, base::cat("structure_alarm:", st->id));
          return st;
        }
      }
    }
    if (target && target->kind == UnitInfoKind::structure && target->subtype == "core" && target->team == base::str(myTeam)) {
      this->lastCoreFireAt = t;
      this->announce(now, AnnouncerEvent::core_under_fire_own, base::none, base::none, 0);
      this->cues->pushEdgeCue(t, base::make<PushEdgeCueSource>({.x = target->x, .y = target->y}), this->listenX, this->listenY, "CORE UNDER FIRE",
                              EdgeCueSeverity::danger, 2.2);
    }
    if (damage->target == selfId) {
      if (damage->attacker == base::none && damage->sourceKind != sim::SourceKind::world) {
        this->say(this->match->seat, VoiceOccasion::fogHit, t);
        // Fog safety: attacker is null -> pass null source so directional cue stays centered and never leaks!
        if ((damage->sourceKind == sim::SourceKind::basicAttack || damage->sourceKind == sim::SourceKind::program) && damage->amount >= 25 &&
            t - this->lastAmbushCueAt >= 4.0) {
          this->lastAmbushCueAt = t;
          this->cues->pushEdgeCue(t, base::none, this->listenX, this->listenY, "UNSEEN HIT", EdgeCueSeverity::warn, 1.3);
        }
      } else if (attacker && attacker->kind == UnitInfoKind::operative) {
        this->say(this->match->seat, VoiceOccasion::hitTaken, t);
      }
    } else if (damage->attacker == selfId && damage->program.has() && damage->program->has() && !(**damage->program).empty() &&
               this->isEnemyOperative(damage->target)) {
      const auto info = this->infoOf(this->match->seat, *damage->program);
      if (info && info->shape.is<CastShapeLine>()) this->say(this->match->seat, VoiceOccasion::skillshotHit, t);
    }
  }

  if (const auto structure = ev.tryAs<sim::ViewEventStructure>()) {
    this->handleStructureEvent(now, *structure, myTeam);
  }
  return base::none;
}

/** matchBridge.ts handleStructureEvent. */
void AudioDirector::handleStructureEvent(double now, base::Ref<sim::ViewEventStructure> ev, sim::TeamName myTeam) {
  const auto st = latestView ? latestView->structures.find([&](base::Ref<sim::StructureView> x) { return x->id == ev->structure; }) : base::none;
  if (!st) return;
  const auto own = st->team == myTeam;
  const auto laneTag = this->multiLane && (st->lane == "top" || st->lane == "bottom") ? base::enumFrom<AnnounceLane>(*st->lane) : base::none;
  if (st->kind == "core" && ev->change == sim::StructureChange::destroyed) {
    // Let the Core explosion peak clear for 0.42 s before speaking so boom never crowds the voice onset.
    this->announce(now, own ? AnnouncerEvent::core_destroyed_own : AnnouncerEvent::core_destroyed_enemy, base::none, base::none, 0.42);
    return;
  }
  if (st->kind == "gate") {
    if (ev->change == sim::StructureChange::down) {
      const auto core = latestView
                            ? latestView->structures.find([&](base::Ref<sim::StructureView> x) { return x->kind == "core" && x->team == st->team; })
                            : base::none;
      const auto coreNewlyOpen = core ? !(this->coreVulnerable.get(core->id).orElse(false)) : false;
      // A Gate that opens the Core is told by obj_core_exposed_* (onFrame); one that falls beside an open Core has its own.
      if (this->everyEvent && !coreNewlyOpen) this->playNews(own ? "obj_gate_own" : "obj_gate_enemy", now / 1000);
      this->announce(now, own ? AnnouncerEvent::gate_down_own : AnnouncerEvent::gate_down_enemy, laneTag,
                     coreNewlyOpen
                         ? base::Null<AnnounceCoreFollowup>(own ? AnnounceCoreFollowup::core_exposed_own : AnnounceCoreFollowup::core_exposed_enemy)
                         : base::none,
                     0.36);
    } else if (ev->change == sim::StructureChange::restored) {
      this->announce(now, own ? AnnouncerEvent::gate_restored_own : AnnouncerEvent::gate_restored_enemy, laneTag, base::none, 0);
    }
    return;
  }
  if (ev->change == sim::StructureChange::destroyed && (st->kind == "outer" || st->kind == "middle")) {
    // The explosion (node_destroyed) has a place and is heard near it; the news is heard wherever the listener is.
    if (this->everyEvent) this->playNews(own ? "obj_node_own" : "obj_node_enemy", now / 1000);
    this->announce(now, own ? AnnouncerEvent::node_lost_own : AnnouncerEvent::node_destroyed_enemy, laneTag, base::none, 0.34);
    if (!own) this->say(this->match->seat, VoiceOccasion::nodeDestroyed, now / 1000);
  }
}

/** matchBridge.ts handleObjective. */
void AudioDirector::handleObjective(double now, base::Ref<sim::ViewEventObjective> ev, sim::TeamName myTeam) {
  const auto t = now / 1000;
  const auto own = ev->team == myTeam;
  const auto laneTag =
      this->multiLane && (ev->lane == "top" || ev->lane == "bottom") ? base::enumFrom<AudioDirectorPendingWreckerAnnLane>(*ev->lane) : base::none;
  const auto relayPos = this->match->map->objectives.find([&](base::Ref<sim::MapObjective> o) { return o->type == "relay"; });
  const auto pitPos = this->match->map->objectives.find([&](base::Ref<sim::MapObjective> o) { return o->type == "wrecker"; });
  if (ev->objective == sim::ViewEventObjectiveObjective::relay && ev->change == sim::ViewEventObjectiveChange::captured && ev->team.has()) {
    // objectives.ts announcementsOf, played by game.ts announceObjective: the interface sound of the capture.
    if (this->everyEvent) this->playNews(own ? "obj_relay_own" : "obj_relay_enemy", t);
    this->announce(now, own ? AnnouncerEvent::relay_captured_own : AnnouncerEvent::relay_captured_enemy, base::none, base::none, 0.24);
    if (relayPos)
      this->cues->pushEdgeCue(t, base::make<PushEdgeCueSource>({.x = relayPos->x, .y = relayPos->y}), this->listenX, this->listenY,
                              own ? "RELAY SECURED" : "ENEMY RELAY", EdgeCueSeverity::objective, 2.0);
  } else if (ev->objective == sim::ViewEventObjectiveObjective::wrecker && ev->change == sim::ViewEventObjectiveChange::spawned) {
    if (this->everyEvent) {
      // objectives.ts announcementsOf: the signal for everybody and a step where it stands.
      this->playNews("obj_wrecker_spawn", t);
      if (pitPos) this->play(base::make<SoundRequest>({.id = "wrecker_step", .x = pitPos->x, .y = pitPos->y}), t);
    }
    this->announce(now, AnnouncerEvent::wrecker_spawned, base::none, base::none, this->everyEvent ? RELAY_CALL_DELAY : 0);
    if (pitPos)
      this->cues->pushEdgeCue(t, base::make<PushEdgeCueSource>({.x = pitPos->x, .y = pitPos->y}), this->listenX, this->listenY, "WRECKER UP",
                              EdgeCueSeverity::objective, 2.2);
  } else if (ev->objective == sim::ViewEventObjectiveObjective::wrecker && ev->change == sim::ViewEventObjectiveChange::taken && ev->team.has()) {
    // Wait for the Wrecker's two-stage collapse & ground landing (onWreckerLanding), with a fog-safe 1.68 s fallback.
    // game.ts announceObjective: the taker's signal 1.72 s on, after the collapse and the landing.
    if (this->everyEvent) this->play(base::make<SoundRequest>({.id = own ? "obj_wrecker_own" : "obj_wrecker_enemy", .delay = 1.72}), t);
    const auto annEv = own ? AudioDirectorPendingWreckerAnnEvent::wrecker_taken_own : AudioDirectorPendingWreckerAnnEvent::wrecker_taken_enemy;
    if (this->pendingWreckerAnn) this->clearTimer(this->pendingWreckerAnn->fallbackTimer);
    const auto fallbackTimer = this->setTimer(now + 1680, TimerKind::wreckerFallback);
    this->pendingWreckerAnn = base::make<AudioDirectorPendingWreckerAnn>({.event = annEv, .lane = laneTag, .fallbackTimer = fallbackTimer});
  }
}

void AudioDirector::setListener(double x, double y, double zoom, double width) {
  listenX = x;
  listenY = y;
  zoomScale = zoom;
  widthScale = width;
}

/** matchBridge.ts onFrame. */
void AudioDirector::onFrame(double now, base::Ref<sim::PlayerView> view, base::Ref<sim::PlayerView> shown, base::Array<base::Ref<EntityState>> states,
                            double renderTick, base::Null<base::Ref<WorldState>> worldState, double listenX, double listenY, double zoomScale,
                            double widthScale) {
  this->runTimers(now);
  const auto t = now / 1000;
  setListener(listenX, listenY, zoomScale, widthScale);
  this->pumpSpeech(t);

  // Walking loops for nearest moving Drones and seen disc swarm.
  const base::Array<std::string> loopIds{"drone_melee_move_loop", "drone_ranged_move_loop", "drone_siege_move_loop", "swarm_hum_loop"};
  const base::Array<base::Null<base::Ref<NearLoop>>> near{base::none, base::none, base::none, base::none};
  for (const auto& s : states) {
    const auto e = s->e;
    double slot = -1;
    if (e->kind == sim::EntityViewKind::drone && e->moveSpeed > 0 && (s->dx != 0 || s->dy != 0)) {
      slot = e->subtype == "ranged" ? 1 : e->subtype == "siege" ? 2 : 0;
    } else if (e->kind == sim::EntityViewKind::neutral && e->subtype == "discs") {
      slot = 3;
    }
    if (slot < 0) continue;
    const auto d = base::inexact::hypot(s->x - listenX, s->y - listenY);
    const auto cur = near[slot];
    if (!cur || d < cur->d) near.set(slot, base::make<NearLoop>({.x = s->x, .y = s->y, .d = d}));
  }
  for (double i = 0; i < loopIds.length(); i++) {
    const auto at = near[i];
    this->loop(loopIds[i], at ? base::Null<base::Ref<Place>>(base::make<Place>({.x = at->x, .y = at->y})) : base::none, base::none, 1, 0.08, false);
  }

  // Wrecker / mech heavy steps (~0.62 s cadence).
  const auto stepMs = now;
  if (stepMs - this->lastStepMs > 620) {
    base::Null<base::Ref<NearLoop>> step = base::none;
    for (const auto& s : states) {
      const auto e = s->e;
      if (e->subtype != "wrecker" || (e->kind != sim::EntityViewKind::drone && e->kind != sim::EntityViewKind::neutral) || (s->dx == 0 && s->dy == 0))
        continue;
      const auto d = base::inexact::hypot(s->x - listenX, s->y - listenY);
      if (!step || d < step->d) step = base::make<NearLoop>({.x = s->x, .y = s->y, .d = d});
    }
    if (step) {
      this->play(base::make<SoundRequest>({.id = "wrecker_step", .x = step->x, .y = step->y}), t);
      this->lastStepMs = stepMs;
    }
  }

  // Zones & ground telegraphs (with warning sound on appearance + landing detonation).
  const base::Set<double> live{};
  for (const auto& z : shown->zones) {
    live.add(z->id);
    if (z->kind == sim::ZoneViewKind::telegraph) {
      if (!this->telegraphs.has(z->id)) {
        this->play(
            base::make<SoundRequest>({.id = "prog_circle_warn", .x = z->x, .y = z->y, .boost = base::str(z->team) != base::str(view->team) ? 1 : 0}),
            t);
        if (base::str(z->team) != base::str(view->team))
          this->cues->pushEdgeCue(t, base::make<PushEdgeCueSource>({.x = z->x, .y = z->y}), listenX, listenY, "INCOMING AREA", EdgeCueSeverity::warn,
                                  1.3);
      }
      this->telegraphs.set(
          z->id, base::make<AudioDirectorTelegraphs>({.x = z->x, .y = z->y, .look = this->lookOf(z->sourceId, z->program), .seen = renderTick}));
      continue;
    }
    if (z->kind == sim::ZoneViewKind::zone && !this->heardZones.has(z->id) && !z->follows) {
      this->heardZones.add(z->id);
      this->play(
          base::make<SoundRequest>({.id = areaSound(this->lookOf(z->sourceId, z->program)), .x = z->x, .y = z->y, .duck = ImpactDuck::program}), t);
    }
  }
  const base::Array<double> gone{};
  for (const auto& id : this->telegraphs.keys()) {
    if (!live.has(id)) gone.push(id);
  }
  for (const auto& id : gone) {
    const auto tg = this->telegraphs.get(id);
    this->telegraphs.del(id);
    if (tg && renderTick - tg->seen < 6)
      this->play(base::make<SoundRequest>({.id = areaSound(tg->look), .x = tg->x, .y = tg->y, .duck = ImpactDuck::program}), t);
  }
  if (this->heardZones.size() > 300) this->heardZones.clear();

  // Structures: lock-on warning, Core exposed/sealed transitions, Core stages & alarm, Gate recharge.
  bool anyCoreExposed = false;
  bool ownCoreExposed = false;
  for (const auto& st : shown->structures) {
    const auto locked =
        st->team != view->team && st->status == sim::StructureViewStatus::up && st->targetId != base::none && st->targetId == view->self->id;
    if (locked && !this->lockedBy.has(st->id)) {
      this->play(base::make<SoundRequest>({.id = "structure_target_warning"}), t);
      // Persistent STRUCTURE LOCK threat badge already indicates lock-on; never stack a duplicate TOWER LOCK pill.
    }
    if (locked)
      this->lockedBy.add(st->id);
    else
      this->lockedBy.del(st->id);

    if (st->kind == "core") {
      const auto wasVuln = this->coreVulnerable.get(st->id);
      if (wasVuln != base::none && wasVuln != st->vulnerable && st->status == sim::StructureViewStatus::up) {
        const auto own = st->team == view->team;
        if (st->vulnerable) {
          // everyEvent: as news, so that "Gate is down" and "Core is exposed", which follow it, are not under it
          // (measured in the engine's mix, the signal was 2 to 5 dB over the call).
          if (this->everyEvent)
            this->playNews(own ? "obj_core_exposed_own" : "obj_core_exposed_enemy", t);
          else
            this->play(base::make<SoundRequest>({.id = own ? "obj_core_exposed_own" : "obj_core_exposed_enemy"}), t);
        } else {
          this->announce(now, own ? AnnouncerEvent::core_sealed_own : AnnouncerEvent::core_sealed_enemy, base::none, base::none, 0);
        }
      }
      this->coreVulnerable.set(st->id, st->vulnerable);
      if (st->vulnerable && st->status == sim::StructureViewStatus::up) {
        anyCoreExposed = true;
        if (st->team == view->team) ownCoreExposed = true;
      }
      if (st->integrity != base::none && st->maxIntegrity > 0) {
        const auto stage = base::floor((1 - *st->integrity / st->maxIntegrity) * 4);
        const auto was = this->coreStage.get(st->id).orElse(0);
        if (stage > was && stage < 4) this->play(base::make<SoundRequest>({.id = "core_damage_stage", .x = st->x, .y = st->y}), t);
        if (stage > was && st->team == view->team && renderTick - this->lastCoreAlarmTick > 240) {
          this->play(base::make<SoundRequest>({.id = "core_alarm"}), t);
          this->lastCoreAlarmTick = renderTick;
        }
        this->coreStage.set(st->id, stage);
      }
    }
    if (st->kind == "gate" && st->status == sim::StructureViewStatus::down && st->backOnlineTick != base::none) {
      const auto left = (*st->backOnlineTick - renderTick) / this->match->tickRate;
      if (left > 0 && left < 4.3 && !this->gateWhine.has(st->id)) {
        this->gateWhine.add(st->id);
        this->play(base::make<SoundRequest>({.id = "gate_recharge", .x = st->x, .y = st->y}), t);
      }
    } else {
      this->gateWhine.del(st->id);
    }
  }

  // Own Operative hard-control (stun/root) threat cue & badge.
  const auto selfEnt = shown->entities.find([&](base::Ref<sim::EntityView> e) { return e->id == view->self->id; });
  const auto disabled = (selfEnt && selfEnt->disabled);
  const auto rooted = (selfEnt && selfEnt->rooted);
  if ((disabled && !this->prevDisabled) || (rooted && !this->prevRooted)) {
    this->play(base::make<SoundRequest>({.id = "prog_cc_hit", .bus = AudioBus::protected_}), t);
  }
  this->prevDisabled = disabled;
  this->prevRooted = rooted;

  // Relay state: open call, own-holder contested call (fog-safe!), capture progress ticks.
  const auto relay = worldState ? worldState->relay : base::none;
  if (relay) {
    if (this->prevRelayUp == false && relay->up) {
      if (this->everyEvent) this->playNews("obj_relay_open", t);
      this->announce(now, AnnouncerEvent::relay_open, base::none, base::none, this->everyEvent ? RELAY_CALL_DELAY : 0);
    }
    this->prevRelayUp = relay->up;
    const auto contested = this->relayContest->update(*relay, view->team);
    if (contested) {
      if (this->everyEvent) this->playNews("obj_relay_contested", t);
      this->announce(now, AnnouncerEvent::relay_contested_own, base::none, base::none, this->everyEvent ? RELAY_CALL_DELAY : 0);
      this->cues->pushEdgeCue(t, base::make<PushEdgeCueSource>({.x = relay->x, .y = relay->y}), listenX, listenY, "RELAY CONTESTED",
                              EdgeCueSeverity::warn, 2.0);
    }
    if (relay->visible && relay->capturing == view->team && relay->progress != base::none) {
      const auto step = base::floor(*relay->progress * 6);
      if (step > this->prevRelayTickStep && step < 6) this->play(base::make<SoundRequest>({.id = "obj_relay_tick", .x = relay->x, .y = relay->y}), t);
      this->prevRelayTickStep = step;
    } else {
      this->prevRelayTickStep = 0;
    }
  }

  // Match start announcer & own Operative start line (timed cleanly after horn decay; skipped if match is ending).
  if (!this->startAnnQueued && this->hornPlayed && !this->endSounded && view->winner == base::none && t - this->startAt >= 2.15) {
    this->startAnnQueued = true;
    this->announce(now, AnnouncerEvent::match_start, base::none, base::none, 0);
  }
  if (!this->startVoiceDone && this->startAnnQueued && !this->endSounded && view->winner == base::none && t - this->startAt >= 3.8 &&
      !this->announcer->isBusy(t)) {
    const auto go = this->say(this->match->seat, VoiceOccasion::matchStart, t);
    if (go || t - this->startAt > 8.5) this->startVoiceDone = true;
  }

  // Low-health warning pulse + Operative lowIntegrity line below 30% Integrity.
  if (view->self->alive && view->self->maxIntegrity > 0 && view->self->integrity / view->self->maxIntegrity < 0.30) {
    if (t - this->lastLowPulseAt >= 2.8) {
      this->lastLowPulseAt = t;
      this->play(base::make<SoundRequest>({.id = "low_health_pulse"}), t);
    }
    if (!this->lowIntegritySaid) {
      this->lowIntegritySaid = true;
      this->say(this->match->seat, VoiceOccasion::lowIntegrity, t);
    }
  }

  // A camp buff of the own Operative ran out while it lived (a death drops them all and has its own sound).
  if (this->everyEvent) {
    const auto alive = view->self->alive;
    const auto held = view->self->buffs.map([](base::Ref<sim::BuffView> b) { return b->name; });
    if (alive && this->heldBuffsAlive && this->heldBuffs.some([&](std::string name) { return !held.includes(name); }))
      this->play(base::make<SoundRequest>({.id = "buff_expired"}), t);
    this->heldBuffs = held;
    this->heldBuffsAlive = alive;
  }

  // Adaptive match music transitions: death pulls back immediately, safe base enters calm sanctuary bed on respawn/Uplink
  // even while a Core is exposed (unless own Core is actively under fire), lane/Core drive resumes on base exit.
  while (this->fightTimes.length() > 0 && t - this->fightTimes[0] > 4.0) this->fightTimes.shift();
  double recentOps = 0;
  for (const auto& ft : this->fightTimes) {
    if (t - ft <= 2.2) recentOps++;
  }
  this->setCrowdDensity(base::min(1, base::max(0, (recentOps - 2) / 7)));
  const auto dead = !view->self->alive;
  const auto ownBase = this->match->map->bases.find([&](base::Ref<sim::MapBase> b) { return b->team == view->team; });
  auto selfPos = this->lastPos(view->self->id);
  if (!selfPos && selfEnt) selfPos = base::make<AudioDirectorLastPosResult>({.x = selfEnt->x, .y = selfEnt->y});
  const auto inOwnBase = (ownBase && selfPos && base::inexact::hypot(selfPos->x - ownBase->x, selfPos->y - ownBase->y) <= ownBase->r);
  const auto safeInBase = (inOwnBase && view->self->alive && t - this->lastCoreFireAt > 3.0);
  this->setMusicContext(base::none, safeInBase, dead);
  if (!this->endSounded) {
    const auto objActive = ((relay && relay->capturing != base::none) ||
                            (worldState && worldState->wrecker && (worldState->wrecker->up || worldState->wrecker->seen != base::none)) ||
                            (worldState && worldState->mechs.length() > 0) || t - this->lastStructureFightAt < 5.0);
    const auto nextIntensity = this->musicDir->update(t, base::make<MusicSignals>({
                                                             .coreExposed = anyCoreExposed || t - this->lastCoreFireAt < 6.0,
                                                             .objectiveActive = objActive,
                                                             .heavyFight = this->fightTimes.length() >= 3,
                                                             .inSafeBase = safeInBase,
                                                             .dead = dead,
                                                         }));
    if (nextIntensity.has()) this->setMusicIntensity(*nextIntensity);
  }

  // Clean match-end choreography: keep full multi-stage core_destroyed playing -> 1.35 s breath -> cyber-noir stinger -> announcer.
  if (view->winner != base::none && !this->endSounded) {
    this->endSounded = true;
    this->cues->clearCombatCues();
    this->stopWorld(true, t);
    const auto won = base::str(*view->winner) == base::str(view->team);
    const auto draw = view->winner == sim::TeamViewWinner::draw;
    this->stinger(won ? "victory" : "defeat", t);
    this->announce(now, draw ? AnnouncerEvent::draw : won ? AnnouncerEvent::victory : AnnouncerEvent::defeat, base::none, base::none, 2.15);
    if (won) {
      this->setTimer(now + 4100, TimerKind::victoryLine);
    }
  }

  // Sync accessibility HUD overlay (subtitles + persistent threats + fog-safe edge cues).
  if (this->endSounded) {
    this->cues->clearCombatCues();
  } else {
    this->cues->setThreats(base::make<SetThreatsState>({
        .structureLock = this->lockedBy.size() > 0,
        .coreUnderFire = t - this->lastCoreFireAt < 5.0,
        .coreExposed = ownCoreExposed,
        .hardControl = disabled ? base::Null<SetThreatsStateHardControl>(SetThreatsStateHardControl::stunned)
                       : rooted ? base::Null<SetThreatsStateHardControl>(SetThreatsStateHardControl::rooted)
                                : base::none,
    }));
  }
  this->shown = this->cues->presentation(
      t, base::make<PresentationSettings>(
             {.subtitles = settings->subtitles, .visualCues = settings->visualCues, .subtitleScale = settings->subtitleScale}));
}

/** matchBridge.ts say. */
base::Null<base::Ref<VoiceGo>> AudioDirector::say(double seat, VoiceOccasion occasion, double t) {
  const auto fig = this->match->roster.get(seat);
  if (!fig || !speaksOn(occasion, this->settings->moreLines)) return base::none;
  const auto own = seat == this->match->seat;
  base::Null<base::Ref<Place>> at = base::none;
  if (!own) {
    const auto e =
        latestView
            ? latestView->entities.find([&](base::Ref<sim::EntityView> x) { return x->kind == sim::EntityViewKind::operative && x->seat == seat; })
            : base::none;
    const auto p = e ? this->lastPos(e->id) : base::none;
    if (!p) return base::none;
    at = base::make<Place>({.x = p->x, .y = p->y});
  }
  const auto prio = own ? occasion == VoiceOccasion::matchStart ? VOICE_PRIORITY()->ownMatchStart
                          : occasion == VoiceOccasion::victory  ? VOICE_PRIORITY()->victory
                                                                : VOICE_PRIORITY()->own
                        : VOICE_PRIORITY()->other;
  return this->sayLine(base::str(fig->figure), occasion, prio, at, t);
}

/** matchBridge.ts isEnemyOperative. */
bool AudioDirector::isEnemyOperative(double id) {
  const auto u = this->unitInfo.get(id);
  return (u && u->kind == UnitInfoKind::operative && u->team != base::str(this->match->team));
}

/** matchBridge.ts programMeta. */
base::Ref<CastMeta> AudioDirector::programMeta(base::Ref<ProgramInfo> info, bool ally) {
  const auto flags =
      defensiveFlagsOf(info->prog->nodes.map([](base::Ref<sim::CNode> node) { return base::make<DefensiveFlagsOfNodes>({.block = node->block}); }));
  return base::make<CastMeta>({
      .shape = *base::enumFrom<CastMetaShape>(base::str(CL_GET(info->shape, kind))),
      .blink = info->shape.is<CastShapeMove>() ? info->shape.as<CastShapeMove>()->blink : false,
      .ally = ally,
      .look = base::str(info->look),
      .hasShield = flags->hasShield,
      .hasHeal = flags->hasHeal,
      .recall = info->recall,
  });
}

/** matchBridge.ts castMetaOf. */
base::Null<base::Ref<CastMeta>> AudioDirector::castMetaOf(base::Null<double> casterId, base::Null<std::string> program, sim::TeamName myTeam) {
  if (casterId == base::none || (!program.has() || program->empty())) return base::none;
  const auto seat = this->seatOfEntity(casterId);
  if (seat < 0) return base::none;
  const auto info = this->infoOf(seat, program);
  if (!info) return base::none;
  const auto member = this->match->roster.get(seat);
  const bool ally = member && member->team == myTeam;
  return this->programMeta(*info, ally);
}

/** game.ts lookOf (the bridge's host option of that name): the damage look of a Program for its sounds. */
std::string AudioDirector::lookOf(base::Null<double> casterId, base::Null<std::string> program) {
  const auto info = this->infoOf(this->seatOfEntity(casterId), program);
  return info ? base::str(info->look) : "tech";
}

/** matchBridge.ts dispose. */
void AudioDirector::dispose(double now) {
  this->runTimers(now);
  if (this->pendingWreckerAnn) {
    this->clearTimer(this->pendingWreckerAnn->fallbackTimer);
    this->pendingWreckerAnn = base::none;
  }
  this->stopWorld(false, now / 1000);
  this->cues->clear();
  this->shown = base::none;
}

// ---------------------------------------------------------------------------------------------------------------
// What the audio module reports back.

/**
 * The line `serial` starts to sound. The browser raises the subtitle then (engine.ts playAnnouncerBuffer; for a
 * figure engine.ts startVoice, after the file's leading silence, which only the audio module can measure): so a
 * figure's line is reported when its speech sets in, and what passed since it was handed out is that silence.
 * `seconds` and `leadSilence` are the file's length and its silent start as the audio module measured them
 * (intents.h SpeechStarted); with `seconds` 0 the length is asked from `lengthOf` and the silence is what passed.
 */
void AudioDirector::speechStarted(double now, double serial, double seconds, double leadSilence) {
  this->runTimers(now);
  const auto t = now / 1000;
  if (this->annLine && this->annLine->serial == serial) {
    this->cues->pushSubtitle(t, "MERIDIAN", this->annLine->text, PushSubtitleKind::announcer,
                             seconds > 0 ? seconds : this->lengthOf(base::cat("ann:", this->settings->announcer, "/", this->annLine->file)));
    return;
  }
  if (this->line && this->line->serial == serial) {
    const auto length = seconds > 0 ? seconds : this->lengthOf(this->line->go->line);
    const auto subDelaySec = seconds > 0 ? leadSilence : t - this->line->sentAt;
    const auto dur = subDelaySec > 0.025 ? base::max(0.6, length - subDelaySec) : length;
    this->cues->pushSubtitle(t, this->line->go->speaker, this->line->go->text, PushSubtitleKind::voice, dur);
  }
}

/**
 * The line `serial` has ended: engine.ts playAnnouncerBuffer's and startVoice's `onended`. A line's real length
 * cannot be decided here, so its end is an input.
 */
void AudioDirector::speechEnded(double now, double serial) {
  this->runTimers(now);
  const auto t = now / 1000;
  const auto ann = this->annLine;
  if (ann && ann->serial == serial) {
    this->annSounding = false;
    this->annLine = base::none;
    if (ann->seq != this->annSeq) return;
    if (ann->rest.length() > 0) {
      const auto next = ann->rest[0];
      const auto tid = this->setTimer(now + base::round(next->delay * 1000), TimerKind::followup);
      const auto timer = this->timerOf(tid);
      if (timer) {
        timer->seq = ann->seq;
        timer->next = next;
        timer->rest = ann->rest.slice(1);
      }
    } else {
      this->finishAnnouncer(t);
    }
    return;
  }
  if (this->line && this->line->serial == serial) {
    this->line = base::none;
    this->speech->ended(t);
    this->pumpSpeech(t);
  }
}

/**
 * The effect `serial` no longer sounds (it ended, or the audio module could not keep it): its voice of the pool is
 * free. engine.ts leaves this to the buffer's length, which pool.ts counts; a sound whose length `lengthOf` did
 * not know is held until this report.
 */
void AudioDirector::voiceDropped(double now, double serial) {
  this->runTimers(now);
  const auto t = now / 1000;
  const auto playing = this->pool->playing(t);
  for (const auto& v : playing) {
    if (v->key == serial) v->end = t;
  }
}

// ---------------------------------------------------------------------------------------------------------------
// The frame's part.

/** What is to be heard and shown in this frame (view/audio.h Audio; engine.ts apply for the gains). */
base::Ref<AudioFrame> AudioDirector::frame(double now) {
  this->runTimers(now);
  const auto t = now / 1000;
  const auto heavyImpact = t < this->heavyDuckUntil;
  const auto personalImpact = t < this->personalDuckUntil;
  const auto programImpact = t < this->programDuckUntil;
  const auto incomingSkillshot = t < this->incomingSkillshotDuckUntil;
  const auto interruptActive = t < this->interruptDuckUntil;
  const auto duck = base::make<DuckState>({
      .threat = t < this->threatUntil,
      .announcer = this->annSounding,
      .voice = this->line != base::none,
      .personalImpact = personalImpact,
      .heavyImpact = heavyImpact,
      .programImpact = programImpact,
      .uplinkChannel = this->uplinkChannelActive,
      .safeBase = this->safeBaseActive,
      .dead = this->deadActive,
  });
  const auto gains = computeBusGains(this->settings, duck, this->musicMode == AudioDirectorMusicMode::menu);
  const auto fast = (duck->threat || duck->announcer || personalImpact || heavyImpact || programImpact);
  const auto incGain =
      incomingDuckGain(base::make<IncomingDuckGainActive>({.announcer = duck->announcer, .voice = duck->voice, .interrupt = interruptActive}));
  const auto trim = crowdTrimGains(this->crowdDensity);
  const auto heavyCarve = heavyImpact || programImpact || this->crowdDensity >= 0.45;

  const base::Array<base::Ref<AudioLoop>> loops{};
  for (const auto& v : this->loops.values()) {
    loops.push(base::make<AudioLoop>({.key = v->key,
                                      .id = v->id,
                                      .positional = v->positional,
                                      .x = v->x,
                                      .y = v->y,
                                      .gain = v->gain,
                                      .rate = v->rate,
                                      .bus = v->bus,
                                      .smoothing = v->smoothing}));
  }

  const base::Array<base::Ref<AudioSubtitle>> subtitles{};
  const base::Array<base::Ref<AudioThreat>> threats{};
  const base::Array<base::Ref<AudioEdgeCue>> edgeCues{};
  if (this->shown) {
    for (const auto& s : this->shown->subtitles)
      subtitles.push(base::make<AudioSubtitle>(
          {.announcer = s->kind == SubtitleEntryKind::announcer, .speaker = s->speaker, .text = s->lines.join(" "), .until = s->expiresAt}));
    for (const auto& b : this->shown->badges)
      threats.push(base::make<AudioThreat>({.kind = base::str(b->id), .text = b->label, .severity = base::str(b->severity)}));
    for (const auto& slot : edgeCueSlots()) {
      const auto group = this->shown->edges.get(slot).orElse({});
      const auto side = slot == EdgeSlot::upperCues   ? AudioEdgeCueSide::upper
                        : slot == EdgeSlot::lowerCues ? AudioEdgeCueSide::lower
                        : slot == EdgeSlot::leftCues  ? AudioEdgeCueSide::left
                                                      : AudioEdgeCueSide::right;
      for (const auto& e : group)
        edgeCues.push(base::make<AudioEdgeCue>({.label = e->label, .severity = base::str(e->severity), .side = side, .until = e->expiresAt}));
    }
  }

  const auto out = base::make<AudioFrame>({
      .sounds = this->outSounds,
      .loops = loops,
      .lines = this->outLines,
      .music = base::make<AudioMusic>({
          .mode = *base::enumFrom<AudioMusicMode>(base::str(this->musicMode)),
          .intensity = this->musicIntensity,
          // musicPlayer.ts setContext
          .lowpassHz = this->deadActive            ? 680.
                       : this->safeBaseActive      ? 2000
                       : this->uplinkChannelActive ? 2400
                       : programImpact             ? 3600
                                                   : 18000,
          .bassCarveDb = heavyCarve ? -4.8 : 0,
          .stinger = this->stingerId,
          .bedLift = this->bedLift,
      }),
      .master = gains->master,
      .busGain = {gains->protected_, gains->sfx, gains->bed, gains->music, gains->announcer, gains->voice},
      // engine.ts apply: protected and announcer always move in 0.02 s; music slower while dead or in an own Uplink.
      .busFast = {true, fast, fast, fast && !this->deadActive && !this->uplinkChannelActive, true, personalImpact || heavyImpact},
      .subBusDb = {incomingSkillshot ? -3.5 : 0, gainToDb(incGain), gainToDb(trim->crowd), gainToDb(trim->ambient)},
      .limiterThresholdDb = gains->limiterThresholdDb,
      .limiterRatio = gains->limiterRatio,
      .mono = this->settings->monoAudio,
      .subtitles = subtitles,
      .threats = threats,
      .edgeCues = edgeCues,
      .subtitleScale = this->shown ? this->shown->scale : this->settings->subtitleScale,
      .worldStop = *base::enumFrom<AudioFrameWorldStop>(base::str(this->outWorldStop)),
  });
  this->outSounds = {};
  this->outLines = {};
  this->outWorldStop = AudioDirectorOutWorldStop::none;
  return out;
}

// ---------------------------------------------------------------------------------------------------------------
// engine.ts AudioEngine: the decisions of its methods.

/** engine.ts setCrowdDensity. */
void AudioDirector::setCrowdDensity(double density) {
  const auto next = base::max(0, base::min(1, density));
  if (base::abs(next - this->crowdDensity) < 0.04) return;
  this->crowdDensity = next;
}

/** engine.ts setMusicContext (null = leave as it is). */
void AudioDirector::setMusicContext(base::Null<bool> uplinkChannel, base::Null<bool> safeBase, base::Null<bool> dead) {
  this->uplinkChannelActive = uplinkChannel.orElse(this->uplinkChannelActive);
  this->safeBaseActive = safeBase.orElse(this->safeBaseActive);
  this->deadActive = dead.orElse(this->deadActive);
}

/** engine.ts triggerThreatDuck. */
void AudioDirector::triggerThreatDuck(double durationSec, double t) {
  const auto until = t + base::min(1.4, base::max(0.35, durationSec));
  if (until > this->threatUntil) {
    this->threatUntil = until;
    this->voices->setThreatBusy(until);
  }
}

/** engine.ts triggerImpactDuck. */
void AudioDirector::triggerImpactDuck(ImpactDuck kind, double durationSec, double t) {
  if (kind == ImpactDuck::none) return;
  if (kind == ImpactDuck::threat) {
    this->triggerThreatDuck(durationSec, t);
    return;
  }
  if (kind == ImpactDuck::interrupt) {
    this->interruptDuckUntil = base::max(this->interruptDuckUntil, t + 0.52);
    this->triggerThreatDuck(base::max(0.45, durationSec), t);
  } else if (kind == ImpactDuck::program) {
    this->programDuckUntil = base::max(this->programDuckUntil, t + 0.26);
  } else if (kind == ImpactDuck::heavy) {
    this->heavyDuckUntil = base::max(this->heavyDuckUntil, t + 0.30);
    this->personalDuckUntil = base::max(this->personalDuckUntil, t + 0.30);
  } else if (kind == ImpactDuck::incomingSkillshot) {
    this->incomingSkillshotDuckUntil = base::max(this->incomingSkillshotDuckUntil, t + 0.16);
    this->heavyDuckUntil = base::max(this->heavyDuckUntil, t + 0.20);
    this->personalDuckUntil = base::max(this->personalDuckUntil, t + 0.20);
  } else {
    this->personalDuckUntil = base::max(this->personalDuckUntil, t + 0.16);
  }
}

/** engine.ts play: the pool's admission, the bus and sub-bus, the duck it starts. */
void AudioDirector::play(base::Ref<SoundRequest> req, double t, const std::string& poolId) {
  const auto info = SOUNDS().get(req->id);
  if (!info || (this->matchOver && !effectAfterEnd(req->id))) return;
  const auto where = spatialize(req->x, req->y, this->listenX, this->listenY, this->zoomScale, this->settings->monoAudio, this->widthScale);
  if (where->gain <= 0.01) return;
  const auto priority = info->priority + (req->boost.orElse(0));
  const auto& voiceId = poolId.empty() ? req->id : poolId;
  const auto d = this->pool->decide(t, voiceId, priority, *info, req->targetKey);
  const auto admitted = d.tryAs<PoolDecisionTrue>();
  if (!admitted) return;
  const auto steals = admitted->steal ? admitted->steal->key : 0;
  double rate = 1;
  if (req->rate != base::none && base::isFinite(*req->rate) && *req->rate > 0.25 && *req->rate < 4) rate = *req->rate;
  const auto busName = req->bus.orElse(info->bus);
  SubBusName subBus = SubBusName::none;
  if (req->incoming.orElse(false) && busName == AudioBus::protected_) {
    subBus = SubBusName::incoming;
  } else if (req->ownCast.orElse(false) && busName == AudioBus::protected_) {
    subBus = SubBusName::ownCast;
  } else if (busName == AudioBus::sfx) {
    if (req->tier == MixTier::ambient)
      subBus = SubBusName::ambient;
    else if (req->tier == MixTier::crowd)
      subBus = SubBusName::crowd;
  }
  const auto tiltDb = req->filterTiltDb.has() && base::abs(*req->filterTiltDb) > 0.05 ? *req->filterTiltDb : 0;
  const auto length = this->lengthOf(req->id);
  const auto seconds = length > 0 ? length / (req->rate.orElse(1)) : HELD;
  const auto key = this->pool->start(t, voiceId, priority, seconds, admitted->steal, info->capGroup, req->targetKey);
  const ImpactDuck duckKind = req->duck.orElse(*base::enumFrom<ImpactDuck>(base::str(info->duck)));
  this->outSounds.push(base::make<AudioSound>({
      .serial = key,
      .id = req->id,
      .positional = req->x != base::none && req->y != base::none,
      .x = req->x.orElse(0),
      .y = req->y.orElse(0),
      .gain = info->gain * (req->gain.orElse(1)),
      .rate = rate,
      .panScale = req->panScale.orElse(1),
      .tiltDb = tiltDb,
      .delay = base::max(0, req->delay.orElse(0)),
      .bus = busName,
      .subBus = subBus,
      .priority = priority,
      .duck = duckKind,
      .steals = steals,
  }));
  if (duckKind != ImpactDuck::none) this->triggerImpactDuck(duckKind, length, t);
}

double AudioDirector::heardAt(double x, double y) {
  return spatialize(x, y, this->listenX, this->listenY, this->zoomScale, this->settings->monoAudio, this->widthScale)->gain;
}

void AudioDirector::playNews(std::string id, double t) {
  this->play(base::make<SoundRequest>({.id = id, .bus = AudioBus::protected_, .incoming = true, .tier = MixTier::own, .panScale = 0}), t);
}

void AudioDirector::onShopToggle(double now) {
  this->runTimers(now);
  if (this->everyEvent) this->play(base::make<SoundRequest>({.id = "ui_click", .gain = 0.8}), now / 1000);
}

/** engine.ts loop (rate null = as it is). The loop's distance gain and pan are the audio module's. */
void AudioDirector::loop(std::string id, base::Null<base::Ref<Place>> at, base::Null<double> rate, double gain, double tau, bool unplaced) {
  if (this->matchOver) return;
  auto v = this->loops.get(id);
  if (!v) {
    if (!at) return;
    const auto sound = SOUNDS().get(id);
    v = base::make<LoopState>({.key = this->nextLoopKey,
                               .id = id,
                               .positional = false,
                               .x = at->x,
                               .y = at->y,
                               .gain = 0,
                               .rate = rate.orElse(1),
                               .bus = sound ? sound->bus : AudioBus::bed,
                               .smoothing = tau});
    this->nextLoopKey++;
    this->loops.set(id, *v);
  }
  if (rate != base::none) v->rate = *rate;
  v->smoothing = tau;
  v->positional = at != base::none && !unplaced;
  if (at) {
    v->x = at->x;
    v->y = at->y;
  }
  if (at) {
    const auto sound = SOUNDS().get(id);
    v->gain = (sound ? sound->gain : 0.6) * gain;
  } else {
    v->gain = 0;
  }
}

/** engine.ts stopWorld (`keepAnnouncer` = the match has ended; then core_destroyed is the effect that stays). */
void AudioDirector::stopWorld(bool keepAnnouncer, double t) {
  this->outWorldStop = keepAnnouncer ? AudioDirectorOutWorldStop::matchEnd : AudioDirectorOutWorldStop::left;
  this->pool->clear();
  this->loops.clear();
  // Kept announcer means the match has ended (left: a new match starts clean): from now on only its end sounds.
  this->matchOver = keepAnnouncer;
  // At the match's end a line in progress is spoken to its end; lines still waiting are not.
  this->speech->dropWaiting(t);
  this->announcer->dropWhere([](AnnouncerEvent event) { return !callAfterEnd(event); });
  if (!keepAnnouncer) {
    this->stopVoiceLine(t);
    this->stopAnnouncer(t);
    this->announcer->reset();
    this->speech->reset();
  }
  this->voices->reset();
  this->threatUntil = 0;
  this->personalDuckUntil = 0;
  this->heavyDuckUntil = 0;
  this->programDuckUntil = 0;
  this->incomingSkillshotDuckUntil = 0;
  this->interruptDuckUntil = 0;
  this->uplinkChannelActive = false;
  this->safeBaseActive = false;
  this->deadActive = false;
  this->crowdDensity = 0;
}

/** engine.ts music with musicPlayer.ts setMode: entering a match starts calm. */
void AudioDirector::music(base::Null<MusicTrack> track) {
  const auto next = track == base::none ? AudioDirectorMusicMode::silent : *base::enumFrom<AudioDirectorMusicMode>(base::str(*track));
  if (next == this->musicMode) return;
  this->musicMode = next;
  this->stingerId = "";
  this->bedLift = 1;
  if (next == AudioDirectorMusicMode::match) this->musicIntensity = MatchMusicIntensity::calm;
}

/** engine.ts setMusicIntensity with musicPlayer.ts setIntensity (the grid and the crossfade are the audio module's). */
void AudioDirector::setMusicIntensity(MatchMusicIntensity intensity) {
  if (this->musicMode != AudioDirectorMusicMode::match || intensity == this->musicIntensity) return;
  this->musicIntensity = intensity;
}

/** engine.ts stinger with musicPlayer.ts playEndStinger: the stems go, the beds rise to 1.45, the stinger after 1.35 s. */
void AudioDirector::stinger(std::string id, double t) {
  if (id == "victory" || id == "defeat") {
    this->musicMode = AudioDirectorMusicMode::matchEnd;
    this->stingerId = id;
    this->bedLift = 1.45;
    return;
  }
  this->play(base::make<SoundRequest>({.id = id}), t);
}

/** engine.ts announce. */
void AudioDirector::announce(double now, AnnouncerEvent event, base::Null<AnnounceLane> lane, base::Null<AnnounceCoreFollowup> coreFollowup,
                             double delaySec) {
  const auto delayMs = base::round(delaySec * 1000);
  if (delayMs > 10) {
    const auto tid = this->setTimer(now + delayMs, TimerKind::announce);
    const auto timer = this->timerOf(tid);
    if (timer) {
      timer->event = event;
      timer->lane = lane.has() ? base::enumFrom<TimerLane>(base::str(*lane)) : base::none;
      timer->coreFollowup = coreFollowup.has() ? base::enumFrom<TimerCoreFollowup>(base::str(*coreFollowup)) : base::none;
    }
  } else {
    this->fireAnnounce(event, lane.has() ? base::enumFrom<FireAnnounceLane>(base::str(*lane)) : base::none,
                       coreFollowup.has() ? base::enumFrom<FireAnnounceCoreFollowup>(base::str(*coreFollowup)) : base::none, now / 1000);
  }
}

/** engine.ts announce, its `fire`. */
void AudioDirector::fireAnnounce(AnnouncerEvent event, base::Null<FireAnnounceLane> lane, base::Null<FireAnnounceCoreFollowup> coreFollowup,
                                 double t) {
  if (this->matchOver && !callAfterEnd(event)) return;
  const auto queued = this->announcer->enqueue(
      t, event,
      base::make<EnqueueOpts>({.lane = base::Null<EnqueueOptsLane>(lane.has() ? base::enumFrom<EnqueueOptsLane>(base::str(*lane)) : base::none),
                               .coreFollowup = base::Null<EnqueueOptsCoreFollowup>(
                                   coreFollowup.has() ? base::enumFrom<EnqueueOptsCoreFollowup>(base::str(*coreFollowup)) : base::none)}));
  if (queued) this->pumpSpeech(t);
}

/** engine.ts pumpSpeech. */
void AudioDirector::pumpSpeech(double t) {
  const auto next = this->speech->next(t, this->announcer);
  if (!next) return;
  if (const auto ann = next->tryAs<NextLineAnnouncer>())
    this->playAnnouncerCall(ann->call, t);
  else
    this->startVoice(next->as<NextLineVoice<base::Ref<VoiceWait>>>()->payload, t);
}

/** engine.ts playAnnouncerCall (every file counts as loaded, so its first file follows at once). */
void AudioDirector::playAnnouncerCall(base::Ref<AnnouncerPlay> call, double t) {
  this->annSeq++;
  const auto seq = this->annSeq;
  this->speech->started(t, call->file);
  this->announcer->setChannelLocked(true);
  this->announcer->markBusy(t + 1.4);
  this->playAnnouncerFile(seq, base::make<Followup>({.event = call->event, .file = call->file, .text = call->text, .delay = 0}),
                          call->followups.slice().map([](base::Ref<AnnouncerPlayFollowups> f) {
                            return base::make<Followup>({.event = f->event, .file = f->file, .text = f->text, .delay = f->delay});
                          }),
                          t);
}

/** engine.ts playAnnouncerBuffer: one file of a call; its end comes back as `speechEnded`. */
void AudioDirector::playAnnouncerFile(double seq, base::Ref<Followup> part, base::Array<base::Ref<Followup>> rest, double t) {
  if (seq != this->annSeq) return;
  const auto voice = this->settings->announcer;
  double totalEst = this->lengthOf(base::cat("ann:", voice, "/", part->file));
  for (const auto& f : rest) {
    const auto known = this->lengthOf(base::cat("ann:", voice, "/", f->file));
    totalEst += f->delay + (known > 0 ? known : 1.4);
  }
  this->annSounding = true;
  this->announcer->setChannelLocked(true);
  this->announcer->markBusy(t + totalEst + 0.22);
  this->lineSerial++;
  this->annLine = base::make<AnnouncerLine>({.serial = this->lineSerial, .seq = seq, .file = part->file, .text = part->text, .rest = rest});
  // engine.ts annKey: a file the chosen voice lacks is taken from "stadium"; which files exist is the audio module's.
  this->outLines.push(base::make<AudioLine>({.serial = this->lineSerial,
                                             .id = base::cat("announcer/", voice, "/", part->file),
                                             .kind = AudioLineKind::announcer,
                                             .positional = false,
                                             .x = 0,
                                             .y = 0,
                                             .gain = 1}));
}

/** engine.ts finishAnnouncer. */
void AudioDirector::finishAnnouncer(double t) {
  this->announcer->setChannelLocked(false);
  this->announcer->markBusy(t + 0.22);
  this->speech->ended(t);
  this->pumpSpeech(t);
}

/** engine.ts stopAnnouncer. */
void AudioDirector::stopAnnouncer(double t) {
  this->annSeq++;
  this->announcer->setChannelLocked(false);
  this->speech->ended(t);
  for (double i = this->timers.length() - 1; i >= 0; i--) {
    if (this->timers[i]->kind == TimerKind::announce || this->timers[i]->kind == TimerKind::followup) this->timers.splice(i, 1);
  }
  this->annSounding = false;
  this->annLine = base::none;
}

/** engine.ts stopVoiceLine. */
void AudioDirector::stopVoiceLine(double t) {
  if (!this->line) return;
  this->line = base::none;
  this->speech->ended(t);
}

/** engine.ts say. */
base::Null<base::Ref<VoiceGo>> AudioDirector::sayLine(std::string figure, VoiceOccasion occasion, double priority, base::Null<base::Ref<Place>> at,
                                                      double t) {
  if (this->matchOver && !lineAfterEnd(occasion)) return base::none;
  const auto lineId = VoiceDirector::lineFor(figure, occasion);
  if (!lineId.has() || lineId->empty()) return base::none;
  const auto where = spatialize(at ? base::Opt<double>(at->x) : base::none, at ? base::Opt<double>(at->y) : base::none, this->listenX, this->listenY,
                                this->zoomScale, this->settings->monoAudio, this->widthScale);
  if (at && where->gain < 0.22) return base::none;
  const auto go = this->voices->request(t, figure, occasion, priority);
  if (!go) return base::none;
  this->speech->wait(go->line, priority, t + VOICE_STALE()[occasion], base::make<VoiceWait>({.go = *go, .figure = figure, .at = at}));
  this->pumpSpeech(t);
  return go;
}

/** engine.ts startVoice: its end comes back as `speechEnded`, its subtitle is raised by `speechStarted`. */
void AudioDirector::startVoice(base::Ref<VoiceWait> wait, double t) {
  this->lineSerial++;
  this->line = base::make<FigureLine>({.serial = this->lineSerial, .go = wait->go, .sentAt = t});
  this->speech->started(t, wait->go->line);
  // A placed line: the audio module pans it by half and plays it at 0.62 + 0.38 x its distance gain (view/audio.h Line).
  this->outLines.push(base::make<AudioLine>({
      .serial = this->lineSerial,
      .id = base::cat("voices/", wait->figure, "/", wait->go->line),
      .kind = AudioLineKind::figure,
      .positional = wait->at != base::none,
      .x = wait->at ? wait->at->x : 0,
      .y = wait->at ? wait->at->y : 0,
      .gain = 1,
  }));
}

// ---------------------------------------------------------------------------------------------------------------
// The browser's timers (window.setTimeout in matchBridge.ts and engine.ts).

double AudioDirector::setTimer(double at, TimerKind kind, double x, double y) {
  const auto id = this->nextTimerId;
  this->nextTimerId++;
  this->timers.push(base::make<Timer>({.id = id,
                                       .at = at,
                                       .kind = kind,
                                       .event = base::none,
                                       .lane = base::none,
                                       .coreFollowup = base::none,
                                       .seq = 0,
                                       .next = base::none,
                                       .rest = {},
                                       .x = x,
                                       .y = y}));
  return id;
}

base::Null<base::Ref<Timer>> AudioDirector::timerOf(double id) {
  for (const auto& timer : this->timers) {
    if (timer->id == id) return timer;
  }
  return base::none;
}

void AudioDirector::clearTimer(double id) {
  for (double i = this->timers.length() - 1; i >= 0; i--) {
    if (this->timers[i]->id == id) this->timers.splice(i, 1);
  }
}

/** Runs what is due, the earliest first, among equals the one set first. */
void AudioDirector::runTimers(double now) {
  for (;;) {
    double pick = -1;
    for (double i = 0; i < this->timers.length(); i++) {
      const auto c = this->timers[i];
      if (c->at > now) continue;
      if (pick < 0 || c->at < this->timers[pick]->at || (c->at == this->timers[pick]->at && c->id < this->timers[pick]->id)) pick = i;
    }
    if (pick < 0) return;
    const auto timer = this->timers[pick];
    this->timers.splice(pick, 1);
    this->fireTimer(timer, now);
  }
}

void AudioDirector::fireTimer(base::Ref<Timer> timer, double now) {
  const auto t = now / 1000;
  if (timer->kind == TimerKind::announce) {
    // engine.ts announce, the delayed `fire`.
    if (timer->event.has())
      this->fireAnnounce(*timer->event, timer->lane.has() ? base::enumFrom<FireAnnounceLane>(base::str(*timer->lane)) : base::none,
                         timer->coreFollowup.has() ? base::enumFrom<FireAnnounceCoreFollowup>(base::str(*timer->coreFollowup)) : base::none, t);
  } else if (timer->kind == TimerKind::wreckerFallback) {
    // matchBridge.ts handleObjective, the fallback when no landing was seen.
    if (!this->pendingWreckerAnn) return;
    const auto p = this->pendingWreckerAnn;
    this->pendingWreckerAnn = base::none;
    this->announce(now, *base::enumFrom<AnnouncerEvent>(base::str(p->event)),
                   p->lane.has() ? base::enumFrom<AnnounceLane>(base::str(*p->lane)) : base::none, base::none, 0);
  } else if (timer->kind == TimerKind::followup) {
    // engine.ts playAnnouncerBuffer, the follow-up after its breath.
    if (timer->seq != this->annSeq) return;
    if (timer->next) this->playAnnouncerFile(timer->seq, *timer->next, timer->rest, t);
  } else if (timer->kind == TimerKind::wreckerLanding) {
    this->onWreckerLanding(now, timer->x, timer->y);
  } else if (timer->kind == TimerKind::wreckerDespawn) {
    this->onWreckerDespawn(now, timer->x, timer->y);
  } else {
    // matchBridge.ts onFrame, the winner's line 4.1 s after the end.
    this->say(this->match->seat, VoiceOccasion::victory, t);
  }
}

}  // namespace cl::client
