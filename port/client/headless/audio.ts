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
import type { MatchStart, PlayerView, TeamName, ViewEvent } from "@cyberlane/protocol";
import { AnnouncerQueue, KillStreakTracker, type AnnouncerEvent, type AnnouncerPlay } from "../../../packages/client/src/audio/announcerModel.ts";
import { AudioCuesModel, edgeCueSlots, type AudioCuePresentation } from "../../../packages/client/src/audio/cuesModel.ts";
import { callAfterEnd, effectAfterEnd, lineAfterEnd } from "../../../packages/client/src/audio/matchEnd.ts";
import { computeBusGains, crowdTrimGains, incomingDuckGain, spatialize, type AudioBus, type DuckState } from "../../../packages/client/src/audio/mixModel.ts";
import { MusicDirector, type MatchMusicIntensity } from "../../../packages/client/src/audio/musicDirector.ts";
import { VoicePool } from "../../../packages/client/src/audio/pool.ts";
import { RelayContest } from "../../../packages/client/src/audio/relayContest.ts";
import type { AudioSettings } from "../../../packages/client/src/audio/settingsModel.ts";
import {
  areaSound,
  castSoundOf,
  defensiveFlagsOf,
  eventSounds,
  figureAttackCue,
  operativeAttackSounds,
  SOUNDS,
  type CastMeta,
  type EventContext,
  type ImpactDuck,
  type SoundEvent,
  type SoundRequest,
  type UnitInfo,
} from "../../../packages/client/src/audio/soundMap.ts";
import { SpeechChannel } from "../../../packages/client/src/audio/speechChannel.ts";
import { killLines, speaksOn, VOICE_PRIORITY, VOICE_STALE, VoiceDirector, type VoiceGo, type VoiceOccasion } from "../../../packages/client/src/audio/voiceDirector.ts";
import type { WorldState } from "../../../packages/client/src/game/objectives.ts";
import type { EntityState } from "../../../packages/client/src/game/timeline.ts";
import type { ActiveUplinkChannel, UplinkTransition } from "../../../packages/client/src/game/uplinkState.ts";
import type { ProgramInfo } from "../../../packages/client/src/programs/model.ts";

/** Effects at once: 20 routine and 4 reserved for threats (engine.ts POOL_SIZE and the pool's reserve). */
const POOL_SIZE = 24;
const POOL_RESERVED = 4;
/** The least time between two lines of other figures (engine.ts, `new VoiceDirector(6.5)`). */
const VOICE_CADENCE = 6.5;
/** A sound of unknown length holds its voice until the audio module reports it gone. */
const HELD = Infinity;

export type SubBusName = "none" | "ownCast" | "incoming" | "crowd" | "ambient";

/** view/audio.h Sound. `gain` is the catalogue's gain times the request's; the distance gain is the audio module's. */
export interface AudioSound {
  serial: number;
  id: string;
  positional: boolean;
  x: number;
  y: number;
  gain: number;
  rate: number;
  panScale: number;
  tiltDb: number;
  delay: number;
  bus: AudioBus;
  subBus: SubBusName;
  priority: number;
  duck: ImpactDuck;
  /** The serial of the voice this sound takes over (it fades over 25 ms), 0 = none. */
  steals: number;
}

/** view/audio.h Loop. `gain` is the catalogue's gain times the request's, 0 while the loop has no place. */
export interface AudioLoop {
  key: number;
  id: string;
  positional: boolean;
  x: number;
  y: number;
  gain: number;
  rate: number;
  bus: AudioBus;
  smoothing: number;
}

/** view/audio.h Line. */
export interface AudioLine {
  serial: number;
  id: string;
  kind: "announcer" | "figure";
  positional: boolean;
  x: number;
  y: number;
  gain: number;
}

/** view/audio.h Music. */
export interface AudioMusic {
  mode: "silent" | "menu" | "match" | "matchEnd";
  intensity: MatchMusicIntensity;
  lowpassHz: number;
  bassCarveDb: number;
  stinger: string;
  bedLift: number;
}

/** view/hud.h Subtitle, ThreatBadge, EdgeCue. Times are seconds on the clock of `now`. */
export interface AudioSubtitle {
  announcer: boolean;
  speaker: string;
  text: string;
  until: number;
}

export interface AudioThreat {
  kind: string;
  text: string;
  severity: string;
}

export interface AudioEdgeCue {
  label: string;
  severity: string;
  side: "upper" | "lower" | "left" | "right";
  until: number;
}

/** view/audio.h Audio with the three lists of view/hud.h the sound fills. */
export interface AudioFrame {
  sounds: AudioSound[];
  loops: AudioLoop[];
  lines: AudioLine[];
  music: AudioMusic;
  master: number;
  /** protected, sfx, bed, music, announcer, voice. */
  busGain: number[];
  busFast: boolean[];
  /** own cast, incoming, crowd, ambient: dB below their bus. */
  subBusDb: number[];
  limiterThresholdDb: number;
  limiterRatio: number;
  mono: boolean;
  subtitles: AudioSubtitle[];
  threats: AudioThreat[];
  edgeCues: AudioEdgeCue[];
  subtitleScale: number;
  /**
   * engine.ts stopWorld, which view/audio.h has no field for: "matchEnd" = every playing effect but core_destroyed
   * fades over 40 ms and the loops stop; "left" = the same with nothing kept, and the line in progress is cut.
   */
  worldStop: "none" | "matchEnd" | "left";
}

interface Place {
  x: number;
  y: number;
}

interface LoopState {
  key: number;
  id: string;
  positional: boolean;
  x: number;
  y: number;
  gain: number;
  rate: number;
  bus: AudioBus;
  smoothing: number;
}

/** What waits in the speech channel for a figure (engine.ts, the channel's payload without the buffer). */
interface VoiceWait {
  go: VoiceGo;
  figure: string;
  at: Place | null;
}

interface Followup {
  event: AnnouncerEvent;
  file: string;
  text: string;
  delay: number;
}

/** The announcer file handed out last and what follows it (engine.ts playAnnouncerBuffer's closure). */
interface AnnouncerLine {
  serial: number;
  seq: number;
  file: string;
  text: string;
  rest: Followup[];
}

interface FigureLine {
  serial: number;
  go: VoiceGo;
  sentAt: number;
}

interface Timer {
  id: number;
  at: number;
  kind: "announce" | "wreckerFallback" | "followup" | "victoryLine";
  event: AnnouncerEvent | null;
  lane: "top" | "bottom" | null;
  coreFollowup: "core_exposed_own" | "core_exposed_enemy" | null;
  seq: number;
  next: Followup | null;
  rest: Followup[];
}

interface NearLoop {
  x: number;
  y: number;
  d: number;
}

function gainToDb(gain: number): number {
  return 20 * Math.log10(gain);
}

export class AudioDirector {
  // ---- matchBridge.ts MatchAudioBridge
  private contactSounds: SoundRequest[] = [];
  private submittedSounds: SoundRequest[] = [];
  private presentingSounds: SoundRequest[] = [];
  private readonly match: MatchStart;
  private readonly settings: AudioSettings;
  private readonly infoOf: (seat: number, program: string | null) => ProgramInfo | null;
  private readonly seatOfEntity: (entityId: number | null) => number;
  private readonly lastPos: (id: number) => { x: number; y: number; maxIntegrity?: number } | undefined;
  private readonly lengthOf: (id: string) => number;
  private readonly cues = new AudioCuesModel();
  private readonly streaks = new KillStreakTracker();
  private readonly musicDir = new MusicDirector();
  private readonly unitInfo = new Map<number, UnitInfo>();
  private readonly heardZones = new Set<number>();
  private readonly telegraphs = new Map<number, { x: number; y: number; look: string; seen: number }>();
  private readonly lockedBy = new Set<number>();
  private readonly coreStage = new Map<number, number>();
  private readonly coreVulnerable = new Map<number, boolean>();
  private readonly gateWhine = new Set<number>();
  private readonly fightTimes: number[] = [];
  private readonly multiLane: boolean;
  private hornPlayed = false;
  private startAnnQueued = false;
  private startVoiceDone = false;
  private startAt = 0;
  private endSounded = false;
  private lowIntegritySaid = false;
  private lastLowPulseAt = -1e9;
  private lastAmbushCueAt = -1e9;
  private lastCoreFireAt = -1e9;
  private lastStructureFightAt = -1e9;
  private lastCoreAlarmTick = -1e9;
  private lastStepMs = 0;
  private prevRelayUp: boolean | null = null;
  private readonly relayContest = new RelayContest();
  private prevRelayTickStep = 0;
  private prevDisabled = false;
  private prevRooted = false;
  private latestView: PlayerView | null = null;
  private listenX = 0;
  private listenY = 0;
  private pendingWreckerAnn: { event: "wrecker_taken_own" | "wrecker_taken_enemy"; lane: "top" | "bottom" | null; fallbackTimer: number } | null = null;

  // ---- engine.ts AudioEngine, the logic's part
  private readonly pool = new VoicePool(POOL_SIZE, POOL_RESERVED);
  private readonly voices = new VoiceDirector(VOICE_CADENCE);
  private readonly announcer = new AnnouncerQueue();
  private readonly speech = new SpeechChannel<VoiceWait>();
  private readonly loops = new Map<string, LoopState>();
  private nextLoopKey = 1;
  private zoomScale = 1;
  private line: FigureLine | null = null;
  private annLine: AnnouncerLine | null = null;
  /** engine.ts annSrc !== null: an announcer file sounds (the duck state "announcer speaking"). */
  private annSounding = false;
  private annSeq = 0;
  private lineSerial = 0;
  private threatUntil = 0;
  private personalDuckUntil = 0;
  private heavyDuckUntil = 0;
  private programDuckUntil = 0;
  private incomingSkillshotDuckUntil = 0;
  private interruptDuckUntil = 0;
  private uplinkChannelActive = false;
  private matchOver = false;
  private safeBaseActive = false;
  private deadActive = false;
  private crowdDensity = 0;

  // ---- musicPlayer.ts MusicPlayer, what view/audio.h Music carries of it
  private musicMode: "silent" | "menu" | "match" | "matchEnd" = "silent";
  private musicIntensity: MatchMusicIntensity = "calm";
  private stingerId = "";
  private bedLift = 1;

  // ---- the browser's timers
  private readonly timers: Timer[] = [];
  private nextTimerId = 1;

  // ---- what `frame` hands out
  private outSounds: AudioSound[] = [];
  private outLines: AudioLine[] = [];
  private outWorldStop: "none" | "matchEnd" | "left" = "none";
  private shown: AudioCuePresentation | null = null;

  /** matchBridge.ts constructor (the preload of matchBridge.ts preloadMatch is the audio module's). */
  constructor(
    match: MatchStart,
    settings: AudioSettings,
    infoOf: (seat: number, program: string | null) => ProgramInfo | null,
    seatOfEntity: (entityId: number | null) => number,
    lastPos: (id: number) => { x: number; y: number; maxIntegrity?: number } | undefined,
    lengthOf?: (id: string) => number,
  ) {
    this.match = match;
    this.settings = settings;
    this.infoOf = infoOf;
    this.seatOfEntity = seatOfEntity;
    this.lastPos = lastPos;
    this.lengthOf = lengthOf ?? ((): number => 0);
    this.multiLane = match.map.lanes.length > 1;
    this.announcer.reset();
    this.voices.reset();
    this.music("match");
  }

  /** matchBridge.ts submittedFrame: a contact's sound starts two presented frames after its event. */
  submittedFrame(now: number): void {
    this.runTimers(now);
    const t = now / 1000;
    for (const sound of this.presentingSounds) this.play(sound, t);
    this.presentingSounds.length = 0;
    const empty = this.presentingSounds;
    this.presentingSounds = this.submittedSounds;
    this.submittedSounds = this.contactSounds;
    this.contactSounds = empty;
  }

  /** matchBridge.ts onOwnAttack. */
  onOwnAttack(now: number, x: number, y: number, attackRange: number, targetId: number | null, meleeOverride?: boolean): void {
    this.runTimers(now);
    const t = now / 1000;
    const melee = meleeOverride ?? attackRange <= 3.0;
    const myFig = this.match.roster[this.match.seat]?.figure ?? null;
    for (const r of operativeAttackSounds(myFig, melee, true, { x, y })) this.play(r, t);
    if (targetId !== null && this.isEnemyOperative(targetId)) this.say(this.match.seat, "beforeHit", t);
  }

  /** matchBridge.ts onOwnCast. */
  onOwnCast(now: number, info: ProgramInfo, x: number, y: number, targetId: number | null): void {
    this.runTimers(now);
    const t = now / 1000;
    // Recall / Uplink channels are scored by the dedicated rising channel loop, break, depart, and arrive cues.
    if (info.recall) return;
    const meta = this.programMeta(info, true);
    this.play({ id: castSoundOf(meta, info.look), x, y, gain: 1.08, boost: 4, bus: "protected", ownCast: true, tier: "own", panScale: 0.25, duck: "program" }, t);
    const figCue = figureAttackCue(this.match.roster[this.match.seat]?.figure);
    if (figCue) this.play({ id: figCue, x, y, gain: 0.24, boost: 1, ownCast: true, tier: "own", panScale: 0.25 }, t);
    if (targetId !== null && this.isEnemyOperative(targetId)) this.say(this.match.seat, "beforeHit", t);
  }

  /** matchBridge.ts onWreckerLanding. */
  onWreckerLanding(now: number, x: number, y: number): void {
    this.runTimers(now);
    const t = now / 1000;
    this.play({ id: "wrecker_ground_impact", x, y, boost: 4, bus: "protected", tier: "own", duck: "threat" }, t);
    const pending = this.pendingWreckerAnn;
    if (pending) {
      this.clearTimer(pending.fallbackTimer);
      this.pendingWreckerAnn = null;
      this.announce(now, pending.event, pending.lane, null, 0.42);
    }
  }

  /** matchBridge.ts onWreckerDespawn. */
  onWreckerDespawn(now: number, x: number, y: number): void {
    this.runTimers(now);
    this.play({ id: "wrecker_despawn", x, y, tier: "own" }, now / 1000);
  }

  /** matchBridge.ts syncUplink. */
  syncUplink(now: number, channels: readonly ActiveUplinkChannel[], transitions: readonly UplinkTransition[]): void {
    this.runTimers(now);
    const t = now / 1000;
    let lead: ActiveUplinkChannel | null = null;
    let leadDist = Infinity;
    for (const ch of channels) {
      if (!ch.active) continue;
      if (ch.own) {
        lead = ch;
        break;
      }
      const d = Math.hypot(ch.x - this.listenX, ch.y - this.listenY);
      if (d < leadDist) {
        lead = ch;
        leadDist = d;
      }
    }
    if (lead) {
      const p = lead.progress;
      this.setMusicContext(lead.own, null, null);
      this.loop("uplink_channel_loop", { x: lead.x, y: lead.y }, 0.86 + 0.68 * p, lead.own ? 0.84 + 0.36 * p : 0.62 + 0.28 * p, 0.035, lead.own);
    } else {
      this.setMusicContext(false, null, null);
      this.loop("uplink_channel_loop", null, null, 1, 0.03, false);
    }

    for (const tr of transitions) {
      if (tr.kind === "break") {
        if (tr.own) this.play({ id: "uplink_break", gain: 1.08, boost: 5, bus: "protected", duck: "interrupt" }, t);
        else this.play({ id: "uplink_break", x: tr.x, y: tr.y, gain: 0.82, boost: 1, bus: "sfx", duck: "none" }, t);
      } else if (tr.kind === "depart") {
        if (tr.own) this.play({ id: "uplink_depart", gain: 1.0, boost: 3, bus: "protected" }, t);
        else this.play({ id: "uplink_depart", x: tr.x, y: tr.y, gain: 0.88, boost: 1, bus: "sfx" }, t);
      } else if (tr.kind === "arrive") {
        // Stagger arrival slightly behind departure so the pull-up snap and base-pad touchdown read as a crisp 1-2 beat.
        if (tr.own) this.play({ id: "uplink_arrive", gain: 1.0, boost: 3, bus: "protected", delay: 0.14 }, t);
        else this.play({ id: "uplink_arrive", x: tr.x, y: tr.y, gain: 0.78, boost: 0, bus: "sfx", delay: 0.10 }, t);
        if (tr.own && !this.endSounded) {
          this.fightTimes.length = 0;
          this.musicDir.resetToBase(t);
          this.setMusicIntensity("base");
          this.setMusicContext(null, true, false);
        }
      }
    }
  }

  /** matchBridge.ts onShopEvent. */
  onShopEvent(now: number, kind: "purchase" | "quote_ok" | "insufficient"): void {
    this.runTimers(now);
    const t = now / 1000;
    if (kind === "purchase") {
      this.play({ id: "ui_purchase" }, t);
      this.say(this.match.seat, "buying", t);
    } else if (kind === "quote_ok") {
      this.play({ id: "ui_quote" }, t);
    } else {
      this.play({ id: "ui_insufficient" }, t);
    }
  }

  /** matchBridge.ts onOwnRespawn. */
  onOwnRespawn(now: number): void {
    this.runTimers(now);
    const t = now / 1000;
    this.lowIntegritySaid = false;
    this.fightTimes.length = 0;
    if (!this.endSounded) {
      this.musicDir.resetToBase(t);
      this.setMusicIntensity("base");
      this.setMusicContext(null, true, false);
    }
    this.play({ id: "op_respawn" }, t);
  }

  /**
   * Whether the match is seen. The horn waits for the first view while it is (the start's announcer call and the own
   * figure's line are timed from the horn). The browser played the horn with the first view, which the server sends
   * when the match starts, before its loading; the browser's loading screen was short. A client whose loading screen
   * stands longer (the engine's, native/client/seam/seamSound.h) sets this from the screen Match on. True by default.
   */
  matchSeen = true;

  /** matchBridge.ts onView. */
  onView(now: number, view: PlayerView): void {
    this.runTimers(now);
    const t = now / 1000;
    this.latestView = view;
    for (const e of view.entities) {
      this.unitInfo.set(e.id, { kind: e.kind, subtype: e.subtype, x: e.x, y: e.y, team: e.team, maxIntegrity: e.maxIntegrity, integrity: e.integrity });
    }
    for (const st of view.structures) {
      this.unitInfo.set(st.id, { kind: "structure", subtype: st.kind, x: st.x, y: st.y, team: st.team, maxIntegrity: st.maxIntegrity, integrity: st.integrity ?? undefined });
    }
    if (this.unitInfo.size > 600) this.unitInfo.delete(this.unitInfo.keys().next().value as number);

    let horn = false;
    if (!this.hornPlayed && this.matchSeen) {
      this.hornPlayed = true;
      this.startAt = t;
      horn = true;
    }

    for (const ev of view.events) {
      if (ev.type === "lastHit") {
        this.play({ id: ev.denied ? "confirm_deny" : "confirm_lasthit" }, t);
      } else if (ev.type === "wave" && ev.wave === 1) {
        this.announce(now, "first_wave", null, null, 0);
      }
    }
    // The browser plays the horn when its file is there, which is after the rest of this function (a promise's turn).
    if (horn) this.stinger("match_start_horn", t);
  }

  /** matchBridge.ts onKill. */
  onKill(now: number, ev: Extract<ViewEvent, { type: "kill" }>, myTeam: TeamName): void {
    this.runTimers(now);
    const t = now / 1000;
    const me = this.match.seat;
    if (ev.killerSeat === me) this.play({ id: "confirm_kill" }, t);
    else if (ev.assistSeats.includes(me)) this.play({ id: "confirm_assist" }, t);

    const teamOf = (s: number): string | undefined => this.match.roster[s]?.team;
    const calls = this.streaks.onKill(t, ev.killerSeat, ev.victimSeat, me, myTeam, teamOf);
    for (const c of calls) this.announce(now, c, null, null, 0);

    // The figures' lines wait in the speech channel behind the announcer's call on the same kill.
    const lines = killLines(ev.killerSeat, ev.victimSeat, me, teamOf, this.settings.moreLines);
    for (const l of lines) this.say(l.seat, l.occasion, t);
  }

  /** matchBridge.ts onEvent. */
  onEvent(now: number, ev: ViewEvent, selfId: number, myTeam: TeamName, shownAlready: boolean): void {
    this.runTimers(now);
    const t = now / 1000;
    if (ev.type === "objective") this.handleObjective(now, ev, myTeam);
    const selfView = this.latestView?.self;
    const selfIntegrityRatio = selfView && selfView.maxIntegrity > 0 ? selfView.integrity / selfView.maxIntegrity : 1;
    const ctx: EventContext = {
      unit: (id: number | null): UnitInfo | null => {
        if (id === null) return null;
        const info = this.unitInfo.get(id);
        const p = this.lastPos(id);
        if (!info) return null;
        if (!p) return info;
        return { kind: info.kind, subtype: info.subtype, x: p.x, y: p.y, team: info.team, maxIntegrity: p.maxIntegrity ?? info.maxIntegrity, integrity: info.integrity };
      },
      selfId,
      myTeam,
      selfIntegrityRatio,
      look: (caster: number | null, program: string | null): string => this.lookOf(caster, program),
      castMeta: (caster: number | null, program: string | null): CastMeta | null => this.castMetaOf(caster, program, myTeam),
      figureOf: (unitId: number | null): string | null => {
        const seat = this.seatOfEntity(unitId);
        return seat >= 0 ? (this.match.roster[seat]?.figure ?? null) : null;
      },
      isMelee: (attackerId: number, targetId?: number | null): boolean => {
        if (targetId !== undefined && targetId !== null) {
          const a = this.lastPos(attackerId) ?? this.unitInfo.get(attackerId);
          const b = this.lastPos(targetId) ?? this.unitInfo.get(targetId);
          if (a && b && Math.hypot(b.x - a.x, b.y - a.y) <= 2.3) return true;
        }
        return attackerId === selfId && (this.latestView?.self.attackRange ?? 5) <= 3.0;
      },
    };

    if (
      ev.type === "attack" ||
      ev.type === "damage" ||
      ev.type === "death" ||
      ev.type === "heal" ||
      ev.type === "cast" ||
      ev.type === "pickup" ||
      ev.type === "structure"
    ) {
      if (shownAlready && (ev.type === "attack" || ev.type === "cast")) return;
      const requests = eventSounds(ev as SoundEvent, ctx);
      for (const r of requests) {
        if (ev.type === "damage") this.contactSounds.push(r);
        else this.play(r, t);
      }
    }

    if (ev.type === "attack") {
      const a = this.unitInfo.get(ev.attacker);
      if (a?.kind === "neutral" && a.subtype === "hounds") this.play({ id: "hound_growl", x: a.x, y: a.y }, t);
      if (a?.kind === "neutral" && a.subtype === "vendor") this.play({ id: "vendor_rattle", x: a.x, y: a.y }, t);
    }

    if (ev.type === "damage") {
      const target = this.unitInfo.get(ev.target);
      const attacker = ev.attacker !== null ? this.unitInfo.get(ev.attacker) : null;
      if (target?.kind === "operative" && attacker?.kind === "operative") {
        this.fightTimes.push(t);
      }
      if (target?.kind === "structure" && (target.subtype === "outer" || target.subtype === "middle" || target.subtype === "gate")) {
        this.lastStructureFightAt = t;
      }
      if (target?.kind === "structure" && target.subtype === "core" && target.team === myTeam) {
        this.lastCoreFireAt = t;
        this.announce(now, "core_under_fire_own", null, null, 0);
        this.cues.pushEdgeCue(t, { x: target.x, y: target.y }, this.listenX, this.listenY, "CORE UNDER FIRE", "danger", 2.2);
      }
      if (ev.target === selfId) {
        if (ev.attacker === null && ev.sourceKind !== "world") {
          this.say(this.match.seat, "fogHit", t);
          // Fog safety: attacker is null -> pass null source so directional cue stays centered and never leaks!
          if ((ev.sourceKind === "basicAttack" || ev.sourceKind === "program") && ev.amount >= 25 && t - this.lastAmbushCueAt >= 4.0) {
            this.lastAmbushCueAt = t;
            this.cues.pushEdgeCue(t, null, this.listenX, this.listenY, "UNSEEN HIT", "warn", 1.3);
          }
        } else if (attacker?.kind === "operative") {
          this.say(this.match.seat, "hitTaken", t);
        }
      } else if (ev.attacker === selfId && ev.program && this.isEnemyOperative(ev.target)) {
        const info = this.infoOf(this.match.seat, ev.program);
        if (info?.shape.kind === "line") this.say(this.match.seat, "skillshotHit", t);
      }
    }

    if (ev.type === "structure") {
      this.handleStructureEvent(now, ev, myTeam);
    }
  }

  /** matchBridge.ts handleStructureEvent. */
  private handleStructureEvent(now: number, ev: Extract<ViewEvent, { type: "structure" }>, myTeam: TeamName): void {
    const st = this.latestView?.structures.find((x) => x.id === ev.structure);
    if (!st) return;
    const own = st.team === myTeam;
    const laneTag = this.multiLane && (st.lane === "top" || st.lane === "bottom") ? st.lane : null;
    if (st.kind === "core" && ev.change === "destroyed") {
      // Let the Core explosion peak clear for 0.42 s before speaking so boom never crowds the voice onset.
      this.announce(now, own ? "core_destroyed_own" : "core_destroyed_enemy", null, null, 0.42);
      return;
    }
    if (st.kind === "gate") {
      if (ev.change === "down") {
        const core = this.latestView?.structures.find((x) => x.kind === "core" && x.team === st.team);
        const coreNewlyOpen = core ? !(this.coreVulnerable.get(core.id) ?? false) : false;
        this.announce(now, own ? "gate_down_own" : "gate_down_enemy", laneTag, coreNewlyOpen ? (own ? "core_exposed_own" : "core_exposed_enemy") : null, 0.36);
      } else if (ev.change === "restored") {
        this.announce(now, own ? "gate_restored_own" : "gate_restored_enemy", laneTag, null, 0);
      }
      return;
    }
    if (ev.change === "destroyed" && (st.kind === "outer" || st.kind === "middle")) {
      this.announce(now, own ? "node_lost_own" : "node_destroyed_enemy", laneTag, null, 0.34);
      if (!own) this.say(this.match.seat, "nodeDestroyed", now / 1000);
    }
  }

  /** matchBridge.ts handleObjective. */
  private handleObjective(now: number, ev: Extract<ViewEvent, { type: "objective" }>, myTeam: TeamName): void {
    const t = now / 1000;
    const own = ev.team === myTeam;
    const laneTag = this.multiLane && (ev.lane === "top" || ev.lane === "bottom") ? ev.lane : null;
    const relayPos = this.match.map.objectives.find((o) => o.type === "relay");
    const pitPos = this.match.map.objectives.find((o) => o.type === "wrecker");
    if (ev.objective === "relay" && ev.change === "captured" && ev.team) {
      this.announce(now, own ? "relay_captured_own" : "relay_captured_enemy", null, null, 0.24);
      if (relayPos) this.cues.pushEdgeCue(t, relayPos, this.listenX, this.listenY, own ? "RELAY SECURED" : "ENEMY RELAY", "objective", 2.0);
    } else if (ev.objective === "wrecker" && ev.change === "spawned") {
      this.announce(now, "wrecker_spawned", null, null, 0);
      if (pitPos) this.cues.pushEdgeCue(t, pitPos, this.listenX, this.listenY, "WRECKER UP", "objective", 2.2);
    } else if (ev.objective === "wrecker" && ev.change === "taken" && ev.team) {
      // Wait for the Wrecker's two-stage collapse & ground landing (onWreckerLanding), with a fog-safe 1.68 s fallback.
      const annEv: "wrecker_taken_own" | "wrecker_taken_enemy" = own ? "wrecker_taken_own" : "wrecker_taken_enemy";
      if (this.pendingWreckerAnn) this.clearTimer(this.pendingWreckerAnn.fallbackTimer);
      const fallbackTimer = this.setTimer(now + 1680, "wreckerFallback");
      this.pendingWreckerAnn = { event: annEv, lane: laneTag, fallbackTimer };
    }
  }

  /** matchBridge.ts onFrame. */
  onFrame(
    now: number,
    view: PlayerView,
    shown: PlayerView,
    states: EntityState[],
    renderTick: number,
    worldState: WorldState | null,
    listenX: number,
    listenY: number,
    zoomScale: number,
  ): void {
    this.runTimers(now);
    const t = now / 1000;
    this.listenX = listenX;
    this.listenY = listenY;
    this.zoomScale = zoomScale;
    this.pumpSpeech(t);

    // Walking loops for nearest moving Drones and seen disc swarm.
    const loopIds = ["drone_melee_move_loop", "drone_ranged_move_loop", "drone_siege_move_loop", "swarm_hum_loop"];
    const near: (NearLoop | null)[] = [null, null, null, null];
    for (const s of states) {
      const e = s.e;
      let slot = -1;
      if (e.kind === "drone" && e.moveSpeed > 0 && (s.dx !== 0 || s.dy !== 0)) {
        slot = e.subtype === "ranged" ? 1 : e.subtype === "siege" ? 2 : 0;
      } else if (e.kind === "neutral" && e.subtype === "discs") {
        slot = 3;
      }
      if (slot < 0) continue;
      const d = Math.hypot(s.x - listenX, s.y - listenY);
      const cur = near[slot];
      if (!cur || d < cur.d) near[slot] = { x: s.x, y: s.y, d };
    }
    for (let i = 0; i < loopIds.length; i++) {
      const at = near[i];
      this.loop(loopIds[i], at ? { x: at.x, y: at.y } : null, null, 1, 0.08, false);
    }

    // Wrecker / mech heavy steps (~0.62 s cadence).
    const stepMs = now;
    if (stepMs - this.lastStepMs > 620) {
      let step: NearLoop | null = null;
      for (const s of states) {
        const e = s.e;
        if (e.subtype !== "wrecker" || (e.kind !== "drone" && e.kind !== "neutral") || (s.dx === 0 && s.dy === 0)) continue;
        const d = Math.hypot(s.x - listenX, s.y - listenY);
        if (!step || d < step.d) step = { x: s.x, y: s.y, d };
      }
      if (step) {
        this.play({ id: "wrecker_step", x: step.x, y: step.y }, t);
        this.lastStepMs = stepMs;
      }
    }

    // Zones & ground telegraphs (with warning sound on appearance + landing detonation).
    const live = new Set<number>();
    for (const z of shown.zones) {
      live.add(z.id);
      if (z.kind === "telegraph") {
        if (!this.telegraphs.has(z.id)) {
          this.play({ id: "prog_circle_warn", x: z.x, y: z.y, boost: z.team !== view.team ? 1 : 0 }, t);
          if (z.team !== view.team) this.cues.pushEdgeCue(t, { x: z.x, y: z.y }, listenX, listenY, "INCOMING AREA", "warn", 1.3);
        }
        this.telegraphs.set(z.id, { x: z.x, y: z.y, look: this.lookOf(z.sourceId, z.program), seen: renderTick });
        continue;
      }
      if (z.kind === "zone" && !this.heardZones.has(z.id) && !z.follows) {
        this.heardZones.add(z.id);
        this.play({ id: areaSound(this.lookOf(z.sourceId, z.program)), x: z.x, y: z.y, duck: "program" }, t);
      }
    }
    const gone: number[] = [];
    for (const id of this.telegraphs.keys()) {
      if (!live.has(id)) gone.push(id);
    }
    for (const id of gone) {
      const tg = this.telegraphs.get(id);
      this.telegraphs.delete(id);
      if (tg && renderTick - tg.seen < 6) this.play({ id: areaSound(tg.look), x: tg.x, y: tg.y, duck: "program" }, t);
    }
    if (this.heardZones.size > 300) this.heardZones.clear();

    // Structures: lock-on warning, Core exposed/sealed transitions, Core stages & alarm, Gate recharge.
    let anyCoreExposed = false;
    let ownCoreExposed = false;
    for (const st of shown.structures) {
      const locked = st.team !== view.team && st.status === "up" && st.targetId !== null && st.targetId === view.self.id;
      if (locked && !this.lockedBy.has(st.id)) {
        this.play({ id: "structure_target_warning" }, t);
        // Persistent STRUCTURE LOCK threat badge already indicates lock-on; never stack a duplicate TOWER LOCK pill.
      }
      if (locked) this.lockedBy.add(st.id);
      else this.lockedBy.delete(st.id);

      if (st.kind === "core") {
        const wasVuln = this.coreVulnerable.get(st.id);
        if (wasVuln !== undefined && wasVuln !== st.vulnerable && st.status === "up") {
          const own = st.team === view.team;
          if (st.vulnerable) {
            this.play({ id: own ? "obj_core_exposed_own" : "obj_core_exposed_enemy" }, t);
          } else {
            this.announce(now, own ? "core_sealed_own" : "core_sealed_enemy", null, null, 0);
          }
        }
        this.coreVulnerable.set(st.id, st.vulnerable);
        if (st.vulnerable && st.status === "up") {
          anyCoreExposed = true;
          if (st.team === view.team) ownCoreExposed = true;
        }
        if (st.integrity !== null && st.maxIntegrity > 0) {
          const stage = Math.floor((1 - st.integrity / st.maxIntegrity) * 4);
          const was = this.coreStage.get(st.id) ?? 0;
          if (stage > was && stage < 4) this.play({ id: "core_damage_stage", x: st.x, y: st.y }, t);
          if (stage > was && st.team === view.team && renderTick - this.lastCoreAlarmTick > 240) {
            this.play({ id: "core_alarm" }, t);
            this.lastCoreAlarmTick = renderTick;
          }
          this.coreStage.set(st.id, stage);
        }
      }
      if (st.kind === "gate" && st.status === "down" && st.backOnlineTick !== null) {
        const left = (st.backOnlineTick - renderTick) / this.match.tickRate;
        if (left > 0 && left < 4.3 && !this.gateWhine.has(st.id)) {
          this.gateWhine.add(st.id);
          this.play({ id: "gate_recharge", x: st.x, y: st.y }, t);
        }
      } else {
        this.gateWhine.delete(st.id);
      }
    }

    // Own Operative hard-control (stun/root) threat cue & badge.
    const selfEnt = shown.entities.find((e) => e.id === view.self.id);
    const disabled = Boolean(selfEnt?.disabled);
    const rooted = Boolean(selfEnt?.rooted);
    if ((disabled && !this.prevDisabled) || (rooted && !this.prevRooted)) {
      this.play({ id: "prog_cc_hit", bus: "protected" }, t);
    }
    this.prevDisabled = disabled;
    this.prevRooted = rooted;

    // Relay state: open call, own-holder contested call (fog-safe!), capture progress ticks.
    const relay = worldState?.relay;
    if (relay) {
      if (this.prevRelayUp === false && relay.up) this.announce(now, "relay_open", null, null, 0);
      this.prevRelayUp = relay.up;
      const contested = this.relayContest.update(relay, view.team);
      if (contested) {
        this.announce(now, "relay_contested_own", null, null, 0);
        this.cues.pushEdgeCue(t, { x: relay.x, y: relay.y }, listenX, listenY, "RELAY CONTESTED", "warn", 2.0);
      }
      if (relay.visible && relay.capturing === view.team && relay.progress !== null) {
        const step = Math.floor(relay.progress * 6);
        if (step > this.prevRelayTickStep && step < 6) this.play({ id: "obj_relay_tick", x: relay.x, y: relay.y }, t);
        this.prevRelayTickStep = step;
      } else {
        this.prevRelayTickStep = 0;
      }
    }

    // Match start announcer & own Operative start line (timed cleanly after horn decay; skipped if match is ending).
    if (!this.startAnnQueued && this.hornPlayed && !this.endSounded && view.winner === null && t - this.startAt >= 2.15) {
      this.startAnnQueued = true;
      this.announce(now, "match_start", null, null, 0);
    }
    if (!this.startVoiceDone && this.startAnnQueued && !this.endSounded && view.winner === null && t - this.startAt >= 3.8 && !this.announcer.isBusy(t)) {
      const go = this.say(this.match.seat, "matchStart", t);
      if (go || t - this.startAt > 8.5) this.startVoiceDone = true;
    }

    // Low-health warning pulse + Operative lowIntegrity line below 30% Integrity.
    if (view.self.alive && view.self.maxIntegrity > 0 && view.self.integrity / view.self.maxIntegrity < 0.30) {
      if (t - this.lastLowPulseAt >= 2.8) {
        this.lastLowPulseAt = t;
        this.play({ id: "low_health_pulse" }, t);
      }
      if (!this.lowIntegritySaid) {
        this.lowIntegritySaid = true;
        this.say(this.match.seat, "lowIntegrity", t);
      }
    }

    // Adaptive match music transitions: death pulls back immediately, safe base enters calm sanctuary bed on respawn/Uplink
    // even while a Core is exposed (unless own Core is actively under fire), lane/Core drive resumes on base exit.
    while (this.fightTimes.length > 0 && t - this.fightTimes[0] > 4.0) this.fightTimes.shift();
    let recentOps = 0;
    for (const ft of this.fightTimes) {
      if (t - ft <= 2.2) recentOps++;
    }
    this.setCrowdDensity(Math.min(1, Math.max(0, (recentOps - 2) / 7)));
    const dead = !view.self.alive;
    const ownBase = this.match.map.bases.find((b) => b.team === view.team);
    const selfPos = this.lastPos(view.self.id) ?? (selfEnt ? { x: selfEnt.x, y: selfEnt.y } : undefined);
    const inOwnBase = Boolean(ownBase && selfPos && Math.hypot(selfPos.x - ownBase.x, selfPos.y - ownBase.y) <= ownBase.r);
    const safeInBase = Boolean(inOwnBase && view.self.alive && t - this.lastCoreFireAt > 3.0);
    this.setMusicContext(null, safeInBase, dead);
    if (!this.endSounded) {
      const objActive = Boolean(
        (relay && relay.capturing !== null) ||
        (worldState?.wrecker && (worldState.wrecker.up || worldState.wrecker.seen !== null)) ||
        (worldState && worldState.mechs.length > 0) ||
        t - this.lastStructureFightAt < 5.0,
      );
      const nextIntensity = this.musicDir.update(t, {
        coreExposed: anyCoreExposed || t - this.lastCoreFireAt < 6.0,
        objectiveActive: objActive,
        heavyFight: this.fightTimes.length >= 3,
        inSafeBase: safeInBase,
        dead,
      });
      if (nextIntensity) this.setMusicIntensity(nextIntensity);
    }

    // Clean match-end choreography: keep full multi-stage core_destroyed playing -> 1.35 s breath -> cyber-noir stinger -> announcer.
    if (view.winner !== null && !this.endSounded) {
      this.endSounded = true;
      this.cues.clearCombatCues();
      this.stopWorld(true, t);
      const won = view.winner === view.team;
      const draw = view.winner === "draw";
      this.stinger(won ? "victory" : "defeat", t);
      this.announce(now, draw ? "draw" : won ? "victory" : "defeat", null, null, 2.15);
      if (won) {
        this.setTimer(now + 4100, "victoryLine");
      }
    }

    // Sync accessibility HUD overlay (subtitles + persistent threats + fog-safe edge cues).
    if (this.endSounded) {
      this.cues.clearCombatCues();
    } else {
      this.cues.setThreats({
        structureLock: this.lockedBy.size > 0,
        coreUnderFire: t - this.lastCoreFireAt < 5.0,
        coreExposed: ownCoreExposed,
        hardControl: disabled ? "stunned" : rooted ? "rooted" : null,
      });
    }
    this.shown = this.cues.presentation(t, this.settings);
  }

  /** matchBridge.ts say. */
  private say(seat: number, occasion: VoiceOccasion, t: number): VoiceGo | null {
    const fig = this.match.roster[seat]?.figure;
    if (!fig || !speaksOn(occasion, this.settings.moreLines)) return null;
    const own = seat === this.match.seat;
    let at: Place | null = null;
    if (!own) {
      const e = this.latestView?.entities.find((x) => x.kind === "operative" && x.seat === seat);
      const p = e ? this.lastPos(e.id) : undefined;
      if (!p) return null;
      at = { x: p.x, y: p.y };
    }
    const prio = own
      ? occasion === "matchStart"
        ? VOICE_PRIORITY.ownMatchStart
        : occasion === "victory"
          ? VOICE_PRIORITY.victory
          : VOICE_PRIORITY.own
      : VOICE_PRIORITY.other;
    return this.sayLine(fig, occasion, prio, at, t);
  }

  /** matchBridge.ts isEnemyOperative. */
  private isEnemyOperative(id: number): boolean {
    const u = this.unitInfo.get(id);
    return Boolean(u && u.kind === "operative" && u.team !== this.match.team);
  }

  /** matchBridge.ts programMeta. */
  private programMeta(info: ProgramInfo, ally: boolean): CastMeta {
    const flags = defensiveFlagsOf(info.prog.nodes);
    return {
      shape: info.shape.kind,
      blink: info.shape.kind === "move" ? info.shape.blink : false,
      ally,
      look: info.look,
      hasShield: flags.hasShield,
      hasHeal: flags.hasHeal,
      recall: info.recall,
    };
  }

  /** matchBridge.ts castMetaOf. */
  private castMetaOf(casterId: number | null, program: string | null, myTeam: TeamName): CastMeta | null {
    if (casterId === null || !program) return null;
    const seat = this.seatOfEntity(casterId);
    if (seat < 0) return null;
    const info = this.infoOf(seat, program);
    if (!info) return null;
    const ally = this.match.roster[seat]?.team === myTeam;
    return this.programMeta(info, ally);
  }

  /** game.ts lookOf (the bridge's host option of that name): the damage look of a Program for its sounds. */
  private lookOf(casterId: number | null, program: string | null): string {
    return this.infoOf(this.seatOfEntity(casterId), program)?.look ?? "tech";
  }

  /** matchBridge.ts dispose. */
  dispose(now: number): void {
    this.runTimers(now);
    if (this.pendingWreckerAnn) {
      this.clearTimer(this.pendingWreckerAnn.fallbackTimer);
      this.pendingWreckerAnn = null;
    }
    this.stopWorld(false, now / 1000);
    this.cues.clear();
    this.shown = null;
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
  speechStarted(now: number, serial: number, seconds = 0, leadSilence = 0): void {
    this.runTimers(now);
    const t = now / 1000;
    if (this.annLine && this.annLine.serial === serial) {
      this.cues.pushSubtitle(t, "MERIDIAN", this.annLine.text, "announcer", seconds > 0 ? seconds : this.lengthOf(`ann:${this.settings.announcer}/${this.annLine.file}`));
      return;
    }
    if (this.line && this.line.serial === serial) {
      const length = seconds > 0 ? seconds : this.lengthOf(this.line.go.line);
      const subDelaySec = seconds > 0 ? leadSilence : t - this.line.sentAt;
      const dur = subDelaySec > 0.025 ? Math.max(0.6, length - subDelaySec) : length;
      this.cues.pushSubtitle(t, this.line.go.speaker, this.line.go.text, "voice", dur);
    }
  }

  /**
   * The line `serial` has ended: engine.ts playAnnouncerBuffer's and startVoice's `onended`. A line's real length
   * cannot be decided here, so its end is an input.
   */
  speechEnded(now: number, serial: number): void {
    this.runTimers(now);
    const t = now / 1000;
    const ann = this.annLine;
    if (ann && ann.serial === serial) {
      this.annSounding = false;
      this.annLine = null;
      if (ann.seq !== this.annSeq) return;
      if (ann.rest.length > 0) {
        const next = ann.rest[0];
        const tid = this.setTimer(now + Math.round(next.delay * 1000), "followup");
        const timer = this.timerOf(tid);
        if (timer) {
          timer.seq = ann.seq;
          timer.next = next;
          timer.rest = ann.rest.slice(1);
        }
      } else {
        this.finishAnnouncer(t);
      }
      return;
    }
    if (this.line && this.line.serial === serial) {
      this.line = null;
      this.speech.ended(t);
      this.pumpSpeech(t);
    }
  }

  /**
   * The effect `serial` no longer sounds (it ended, or the audio module could not keep it): its voice of the pool is
   * free. engine.ts leaves this to the buffer's length, which pool.ts counts; a sound whose length `lengthOf` did
   * not know is held until this report.
   */
  voiceDropped(now: number, serial: number): void {
    this.runTimers(now);
    const t = now / 1000;
    const playing = this.pool.playing(t);
    for (const v of playing) {
      if (v.key === serial) v.end = t;
    }
  }

  // ---------------------------------------------------------------------------------------------------------------
  // The frame's part.

  /** What is to be heard and shown in this frame (view/audio.h Audio; engine.ts apply for the gains). */
  frame(now: number): AudioFrame {
    this.runTimers(now);
    const t = now / 1000;
    const heavyImpact = t < this.heavyDuckUntil;
    const personalImpact = t < this.personalDuckUntil;
    const programImpact = t < this.programDuckUntil;
    const incomingSkillshot = t < this.incomingSkillshotDuckUntil;
    const interruptActive = t < this.interruptDuckUntil;
    const duck: DuckState = {
      threat: t < this.threatUntil,
      announcer: this.annSounding,
      voice: this.line !== null,
      personalImpact,
      heavyImpact,
      programImpact,
      uplinkChannel: this.uplinkChannelActive,
      safeBase: this.safeBaseActive,
      dead: this.deadActive,
    };
    const gains = computeBusGains(this.settings, duck, this.musicMode === "menu");
    const fast = Boolean(duck.threat || duck.announcer || personalImpact || heavyImpact || programImpact);
    const incGain = incomingDuckGain({ announcer: duck.announcer, voice: duck.voice, interrupt: interruptActive });
    const trim = crowdTrimGains(this.crowdDensity);
    const heavyCarve = heavyImpact || programImpact || this.crowdDensity >= 0.45;

    const loops: AudioLoop[] = [];
    for (const v of this.loops.values()) {
      loops.push({ key: v.key, id: v.id, positional: v.positional, x: v.x, y: v.y, gain: v.gain, rate: v.rate, bus: v.bus, smoothing: v.smoothing });
    }

    const subtitles: AudioSubtitle[] = [];
    const threats: AudioThreat[] = [];
    const edgeCues: AudioEdgeCue[] = [];
    if (this.shown) {
      for (const s of this.shown.subtitles) subtitles.push({ announcer: s.kind === "announcer", speaker: s.speaker, text: s.lines.join(" "), until: s.expiresAt });
      for (const b of this.shown.badges) threats.push({ kind: b.id, text: b.label, severity: b.severity });
      for (const slot of edgeCueSlots) {
        const group = this.shown.edges.get(slot) ?? [];
        const side = slot === "upperCues" ? "upper" : slot === "lowerCues" ? "lower" : slot === "leftCues" ? "left" : "right";
        for (const e of group) edgeCues.push({ label: e.label, severity: e.severity, side, until: e.expiresAt });
      }
    }

    const out: AudioFrame = {
      sounds: this.outSounds,
      loops,
      lines: this.outLines,
      music: {
        mode: this.musicMode,
        intensity: this.musicIntensity,
        // musicPlayer.ts setContext
        lowpassHz: this.deadActive ? 680 : this.safeBaseActive ? 2000 : this.uplinkChannelActive ? 2400 : programImpact ? 3600 : 18000,
        bassCarveDb: heavyCarve ? -4.8 : 0,
        stinger: this.stingerId,
        bedLift: this.bedLift,
      },
      master: gains.master,
      busGain: [gains.protected, gains.sfx, gains.bed, gains.music, gains.announcer, gains.voice],
      // engine.ts apply: protected and announcer always move in 0.02 s; music slower while dead or in an own Uplink.
      busFast: [true, fast, fast, fast && !this.deadActive && !this.uplinkChannelActive, true, personalImpact || heavyImpact],
      subBusDb: [incomingSkillshot ? -3.5 : 0, gainToDb(incGain), gainToDb(trim.crowd), gainToDb(trim.ambient)],
      limiterThresholdDb: gains.limiterThresholdDb,
      limiterRatio: gains.limiterRatio,
      mono: this.settings.monoAudio,
      subtitles,
      threats,
      edgeCues,
      subtitleScale: this.shown ? this.shown.scale : this.settings.subtitleScale,
      worldStop: this.outWorldStop,
    };
    this.outSounds = [];
    this.outLines = [];
    this.outWorldStop = "none";
    return out;
  }

  // ---------------------------------------------------------------------------------------------------------------
  // engine.ts AudioEngine: the decisions of its methods.

  /** engine.ts setCrowdDensity. */
  private setCrowdDensity(density: number): void {
    const next = Math.max(0, Math.min(1, density));
    if (Math.abs(next - this.crowdDensity) < 0.04) return;
    this.crowdDensity = next;
  }

  /** engine.ts setMusicContext (null = leave as it is). */
  private setMusicContext(uplinkChannel: boolean | null, safeBase: boolean | null, dead: boolean | null): void {
    this.uplinkChannelActive = uplinkChannel ?? this.uplinkChannelActive;
    this.safeBaseActive = safeBase ?? this.safeBaseActive;
    this.deadActive = dead ?? this.deadActive;
  }

  /** engine.ts triggerThreatDuck. */
  private triggerThreatDuck(durationSec: number, t: number): void {
    const until = t + Math.min(1.4, Math.max(0.35, durationSec));
    if (until > this.threatUntil) {
      this.threatUntil = until;
      this.voices.setThreatBusy(until);
    }
  }

  /** engine.ts triggerImpactDuck. */
  private triggerImpactDuck(kind: ImpactDuck, durationSec: number, t: number): void {
    if (kind === "none") return;
    if (kind === "threat") {
      this.triggerThreatDuck(durationSec, t);
      return;
    }
    if (kind === "interrupt") {
      this.interruptDuckUntil = Math.max(this.interruptDuckUntil, t + 0.52);
      this.triggerThreatDuck(Math.max(0.45, durationSec), t);
    } else if (kind === "program") {
      this.programDuckUntil = Math.max(this.programDuckUntil, t + 0.26);
    } else if (kind === "heavy") {
      this.heavyDuckUntil = Math.max(this.heavyDuckUntil, t + 0.30);
      this.personalDuckUntil = Math.max(this.personalDuckUntil, t + 0.30);
    } else if (kind === "incomingSkillshot") {
      this.incomingSkillshotDuckUntil = Math.max(this.incomingSkillshotDuckUntil, t + 0.16);
      this.heavyDuckUntil = Math.max(this.heavyDuckUntil, t + 0.20);
      this.personalDuckUntil = Math.max(this.personalDuckUntil, t + 0.20);
    } else {
      this.personalDuckUntil = Math.max(this.personalDuckUntil, t + 0.16);
    }
  }

  /** engine.ts play: the pool's admission, the bus and sub-bus, the duck it starts. */
  private play(req: SoundRequest, t: number): void {
    const info = SOUNDS[req.id];
    if (!info || (this.matchOver && !effectAfterEnd(req.id))) return;
    const where = spatialize(req.x, req.y, this.listenX, this.listenY, this.zoomScale, this.settings.monoAudio);
    if (where.gain <= 0.01) return;
    const priority = info.priority + (req.boost ?? 0);
    const d = this.pool.decide(t, req.id, priority, info, req.targetKey);
    if (!d.play) return;
    const steals = d.steal ? d.steal.key : 0;
    let rate = 1;
    if (req.rate !== undefined && Number.isFinite(req.rate) && req.rate > 0.25 && req.rate < 4) rate = req.rate;
    const busName = req.bus ?? info.bus;
    let subBus: SubBusName = "none";
    if (req.incoming && busName === "protected") {
      subBus = "incoming";
    } else if (req.ownCast && busName === "protected") {
      subBus = "ownCast";
    } else if (busName === "sfx") {
      if (req.tier === "ambient") subBus = "ambient";
      else if (req.tier === "crowd") subBus = "crowd";
    }
    const tiltDb = req.filterTiltDb && Math.abs(req.filterTiltDb) > 0.05 ? req.filterTiltDb : 0;
    const length = this.lengthOf(req.id);
    const seconds = length > 0 ? length / (req.rate ?? 1) : HELD;
    const key = this.pool.start(t, req.id, priority, seconds, d.steal, info.capGroup ?? null, req.targetKey);
    const duckKind: ImpactDuck = req.duck ?? info.duck;
    this.outSounds.push({
      serial: key,
      id: req.id,
      positional: req.x !== undefined && req.y !== undefined,
      x: req.x ?? 0,
      y: req.y ?? 0,
      gain: info.gain * (req.gain ?? 1),
      rate,
      panScale: req.panScale ?? 1,
      tiltDb,
      delay: Math.max(0, req.delay ?? 0),
      bus: busName,
      subBus,
      priority,
      duck: duckKind,
      steals,
    });
    if (duckKind !== "none") this.triggerImpactDuck(duckKind, length, t);
  }

  /** engine.ts loop (rate null = as it is). The loop's distance gain and pan are the audio module's. */
  private loop(id: string, at: Place | null, rate: number | null, gain: number, tau: number, unplaced: boolean): void {
    if (this.matchOver) return;
    let v = this.loops.get(id);
    if (!v) {
      if (!at) return;
      v = { key: this.nextLoopKey, id, positional: false, x: at.x, y: at.y, gain: 0, rate: rate ?? 1, bus: SOUNDS[id]?.bus ?? "bed", smoothing: tau };
      this.nextLoopKey++;
      this.loops.set(id, v);
    }
    if (rate !== null) v.rate = rate;
    v.smoothing = tau;
    v.positional = at !== null && !unplaced;
    if (at) {
      v.x = at.x;
      v.y = at.y;
    }
    v.gain = at ? (SOUNDS[id]?.gain ?? 0.6) * gain : 0;
  }

  /** engine.ts stopWorld (`keepAnnouncer` = the match has ended; then core_destroyed is the effect that stays). */
  private stopWorld(keepAnnouncer: boolean, t: number): void {
    this.outWorldStop = keepAnnouncer ? "matchEnd" : "left";
    this.pool.clear();
    this.loops.clear();
    // Kept announcer means the match has ended (left: a new match starts clean): from now on only its end sounds.
    this.matchOver = keepAnnouncer;
    // At the match's end a line in progress is spoken to its end; lines still waiting are not.
    this.speech.dropWaiting(t);
    this.announcer.dropWhere((event) => !callAfterEnd(event));
    if (!keepAnnouncer) {
      this.stopVoiceLine(t);
      this.stopAnnouncer(t);
      this.announcer.reset();
      this.speech.reset();
    }
    this.voices.reset();
    this.threatUntil = 0;
    this.personalDuckUntil = 0;
    this.heavyDuckUntil = 0;
    this.programDuckUntil = 0;
    this.incomingSkillshotDuckUntil = 0;
    this.interruptDuckUntil = 0;
    this.uplinkChannelActive = false;
    this.safeBaseActive = false;
    this.deadActive = false;
    this.crowdDensity = 0;
  }

  /** engine.ts music with musicPlayer.ts setMode: entering a match starts calm. */
  private music(track: "menu" | "match" | null): void {
    const next = track === null ? "silent" : track;
    if (next === this.musicMode) return;
    this.musicMode = next;
    this.stingerId = "";
    this.bedLift = 1;
    if (next === "match") this.musicIntensity = "calm";
  }

  /** engine.ts setMusicIntensity with musicPlayer.ts setIntensity (the grid and the crossfade are the audio module's). */
  private setMusicIntensity(intensity: MatchMusicIntensity): void {
    if (this.musicMode !== "match" || intensity === this.musicIntensity) return;
    this.musicIntensity = intensity;
  }

  /** engine.ts stinger with musicPlayer.ts playEndStinger: the stems go, the beds rise to 1.45, the stinger after 1.35 s. */
  private stinger(id: string, t: number): void {
    if (id === "victory" || id === "defeat") {
      this.musicMode = "matchEnd";
      this.stingerId = id;
      this.bedLift = 1.45;
      return;
    }
    this.play({ id }, t);
  }

  /** engine.ts announce. */
  private announce(
    now: number,
    event: AnnouncerEvent,
    lane: "top" | "bottom" | null,
    coreFollowup: "core_exposed_own" | "core_exposed_enemy" | null,
    delaySec: number,
  ): void {
    const delayMs = Math.round(delaySec * 1000);
    if (delayMs > 10) {
      const tid = this.setTimer(now + delayMs, "announce");
      const timer = this.timerOf(tid);
      if (timer) {
        timer.event = event;
        timer.lane = lane;
        timer.coreFollowup = coreFollowup;
      }
    } else {
      this.fireAnnounce(event, lane, coreFollowup, now / 1000);
    }
  }

  /** engine.ts announce, its `fire`. */
  private fireAnnounce(event: AnnouncerEvent, lane: "top" | "bottom" | null, coreFollowup: "core_exposed_own" | "core_exposed_enemy" | null, t: number): void {
    if (this.matchOver && !callAfterEnd(event)) return;
    const queued = this.announcer.enqueue(t, event, { lane, coreFollowup });
    if (queued) this.pumpSpeech(t);
  }

  /** engine.ts pumpSpeech. */
  private pumpSpeech(t: number): void {
    const next = this.speech.next(t, this.announcer);
    if (!next) return;
    if (next.kind === "announcer") this.playAnnouncerCall(next.call, t);
    else this.startVoice(next.payload, t);
  }

  /** engine.ts playAnnouncerCall (every file counts as loaded, so its first file follows at once). */
  private playAnnouncerCall(call: AnnouncerPlay, t: number): void {
    this.annSeq++;
    const seq = this.annSeq;
    this.speech.started(t, call.file);
    this.announcer.setChannelLocked(true);
    this.announcer.markBusy(t + 1.4);
    this.playAnnouncerFile(seq, { event: call.event, file: call.file, text: call.text, delay: 0 }, call.followups.slice(), t);
  }

  /** engine.ts playAnnouncerBuffer: one file of a call; its end comes back as `speechEnded`. */
  private playAnnouncerFile(seq: number, part: Followup, rest: Followup[], t: number): void {
    if (seq !== this.annSeq) return;
    const voice = this.settings.announcer;
    let totalEst = this.lengthOf(`ann:${voice}/${part.file}`);
    for (const f of rest) {
      const known = this.lengthOf(`ann:${voice}/${f.file}`);
      totalEst += f.delay + (known > 0 ? known : 1.4);
    }
    this.annSounding = true;
    this.announcer.setChannelLocked(true);
    this.announcer.markBusy(t + totalEst + 0.22);
    this.lineSerial++;
    this.annLine = { serial: this.lineSerial, seq, file: part.file, text: part.text, rest };
    // engine.ts annKey: a file the chosen voice lacks is taken from "stadium"; which files exist is the audio module's.
    this.outLines.push({ serial: this.lineSerial, id: `announcer/${voice}/${part.file}`, kind: "announcer", positional: false, x: 0, y: 0, gain: 1 });
  }

  /** engine.ts finishAnnouncer. */
  private finishAnnouncer(t: number): void {
    this.announcer.setChannelLocked(false);
    this.announcer.markBusy(t + 0.22);
    this.speech.ended(t);
    this.pumpSpeech(t);
  }

  /** engine.ts stopAnnouncer. */
  private stopAnnouncer(t: number): void {
    this.annSeq++;
    this.announcer.setChannelLocked(false);
    this.speech.ended(t);
    for (let i = this.timers.length - 1; i >= 0; i--) {
      if (this.timers[i].kind === "announce" || this.timers[i].kind === "followup") this.timers.splice(i, 1);
    }
    this.annSounding = false;
    this.annLine = null;
  }

  /** engine.ts stopVoiceLine. */
  private stopVoiceLine(t: number): void {
    if (!this.line) return;
    this.line = null;
    this.speech.ended(t);
  }

  /** engine.ts say. */
  private sayLine(figure: string, occasion: VoiceOccasion, priority: number, at: Place | null, t: number): VoiceGo | null {
    if (this.matchOver && !lineAfterEnd(occasion)) return null;
    const lineId = VoiceDirector.lineFor(figure, occasion);
    if (!lineId) return null;
    const where = spatialize(at?.x, at?.y, this.listenX, this.listenY, this.zoomScale, this.settings.monoAudio);
    if (at && where.gain < 0.22) return null;
    const go = this.voices.request(t, figure, occasion, priority);
    if (!go) return null;
    this.speech.wait(go.line, priority, t + VOICE_STALE[occasion], { go, figure, at });
    this.pumpSpeech(t);
    return go;
  }

  /** engine.ts startVoice: its end comes back as `speechEnded`, its subtitle is raised by `speechStarted`. */
  private startVoice(wait: VoiceWait, t: number): void {
    this.lineSerial++;
    this.line = { serial: this.lineSerial, go: wait.go, sentAt: t };
    this.speech.started(t, wait.go.line);
    // A placed line: the audio module pans it by half and plays it at 0.62 + 0.38 x its distance gain (view/audio.h Line).
    this.outLines.push({
      serial: this.lineSerial,
      id: `voices/${wait.figure}/${wait.go.line}`,
      kind: "figure",
      positional: wait.at !== null,
      x: wait.at ? wait.at.x : 0,
      y: wait.at ? wait.at.y : 0,
      gain: 1,
    });
  }

  // ---------------------------------------------------------------------------------------------------------------
  // The browser's timers (window.setTimeout in matchBridge.ts and engine.ts).

  private setTimer(at: number, kind: Timer["kind"]): number {
    const id = this.nextTimerId;
    this.nextTimerId++;
    this.timers.push({ id, at, kind, event: null, lane: null, coreFollowup: null, seq: 0, next: null, rest: [] });
    return id;
  }

  private timerOf(id: number): Timer | null {
    for (const timer of this.timers) {
      if (timer.id === id) return timer;
    }
    return null;
  }

  private clearTimer(id: number): void {
    for (let i = this.timers.length - 1; i >= 0; i--) {
      if (this.timers[i].id === id) this.timers.splice(i, 1);
    }
  }

  /** Runs what is due, the earliest first, among equals the one set first. */
  private runTimers(now: number): void {
    for (;;) {
      let pick = -1;
      for (let i = 0; i < this.timers.length; i++) {
        const c = this.timers[i];
        if (c.at > now) continue;
        if (pick < 0 || c.at < this.timers[pick].at || (c.at === this.timers[pick].at && c.id < this.timers[pick].id)) pick = i;
      }
      if (pick < 0) return;
      const timer = this.timers[pick];
      this.timers.splice(pick, 1);
      this.fireTimer(timer, now);
    }
  }

  private fireTimer(timer: Timer, now: number): void {
    const t = now / 1000;
    if (timer.kind === "announce") {
      // engine.ts announce, the delayed `fire`.
      if (timer.event) this.fireAnnounce(timer.event, timer.lane, timer.coreFollowup, t);
    } else if (timer.kind === "wreckerFallback") {
      // matchBridge.ts handleObjective, the fallback when no landing was seen.
      if (!this.pendingWreckerAnn) return;
      const p = this.pendingWreckerAnn;
      this.pendingWreckerAnn = null;
      this.announce(now, p.event, p.lane, null, 0);
    } else if (timer.kind === "followup") {
      // engine.ts playAnnouncerBuffer, the follow-up after its breath.
      if (timer.seq !== this.annSeq) return;
      if (timer.next) this.playAnnouncerFile(timer.seq, timer.next, timer.rest, t);
    } else {
      // matchBridge.ts onFrame, the winner's line 4.1 s after the end.
      this.say(this.match.seat, "victory", t);
    }
  }
}
