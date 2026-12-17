// Match audio bridge: connects Game views/events/structures/objectives to AudioEngine, Announcer, Music & Cues.
import type { MatchStart, PlayerView, TeamName, ViewEvent } from "@cyberlane/protocol";
import type { EntityState } from "../game/timeline.ts";
import type { WorldState } from "../game/objectives.ts";
import type { TransientLayoutView } from "../game/hud/transientLayoutView.ts";
import type { ActiveUplinkChannel, UplinkTransition } from "../game/uplinkState.ts";
import type { ProgramInfo } from "../programs/model.ts";
import type { Settings } from "../settings.ts";
import { ANNOUNCER_EVENTS, KillStreakTracker, type AnnouncerEvent } from "./announcerModel.ts";
import { AudioCuesModel } from "./cuesModel.ts";
import { AudioCuesView } from "./cuesView.ts";
import type { AudioEngine } from "./engine.ts";
import { MusicDirector } from "./musicDirector.ts";
import {
  areaSound,
  castSoundOf,
  defensiveFlagsOf,
  eventSounds,
  figureAttackCue,
  figureAttackVariants,
  figureHitCue,
  operativeAttackSounds,
  SOUNDS,
  VOICE_LINES,
  VOICE_PRIORITY,
  type CastMeta,
  type SoundEvent,
  type SoundRequest,
  type UnitInfo,
  type VoiceOccasion,
} from "./soundMap.ts";
import { RelayContest } from "./relayContest.ts";
import { killLines, speaksOn } from "./voiceDirector.ts";

export interface MatchAudioHost {
  audio: AudioEngine;
  match: MatchStart;
  settings: Settings;
  transients: TransientLayoutView;
  infoOf(seat: number, program: string): ProgramInfo | null;
  lookOf(casterId: number | null, program: string | null): string;
  seatOfEntity(entityId: number | null): number;
  lastPos(id: number): { x: number; y: number; maxIntegrity?: number } | undefined;
}

const TIER1_SFX = [
  "match_start_horn",
  "ui_purchase",
  "ui_quote",
  "ui_insufficient",
  "ui_ping",
  "confirm_lasthit",
  "confirm_deny",
  "confirm_kill",
  "confirm_assist",
  "op_attack_ranged",
  "op_attack_melee",
  "own_hit_confirm",
  "own_hit_heavy",
  "heavy_hit_impact",
  "incoming_damage_light_1",
  "incoming_damage_light_2",
  "incoming_damage_light_3",
  "incoming_damage_light_4",
  "incoming_damage",
  "incoming_damage_2",
  "incoming_damage_3",
  "incoming_damage_4",
  "incoming_damage_low",
  "incoming_damage_low_2",
  "incoming_damage_low_3",
  "incoming_distress",
  "op_hit",
  "structure_hit",
  "shield_hit",
  "shield_up",
  "heal_pulse",
  "op_death_enemy",
  "op_death_ally",
  "op_respawn",
  "low_health_pulse",
  "structure_target_warning",
  "core_alarm",
  "wrecker_collapse",
  "wrecker_ground_impact",
  "wrecker_despawn",
  "prog_cc_hit",
  "prog_circle_warn",
  "prog_line_ally",
  "prog_line_enemy",
  "prog_cone_ally",
  "prog_cone_enemy",
  "prog_nova_ally",
  "prog_nova_enemy",
  "prog_target_ally",
  "prog_target_enemy",
  "prog_move_dash",
  "prog_move_blink",
  "uplink_channel_loop",
  "uplink_break",
  "uplink_depart",
  "uplink_arrive",
  "tech_cast",
  "tech_hit",
  "kinetic_cast",
  "kinetic_hit",
  "override_cast",
  "override_hit",
];

const TIER1_ANN: AnnouncerEvent[] = [
  "match_start",
  "first_wave",
  "kill_you",
  "kill_ally",
  "death_you",
  "death_ally",
  "multi2_own",
  "multi2_enemy",
  "node_lost_own",
  "node_destroyed_enemy",
  "gate_down_own",
  "gate_down_enemy",
  "gate_restored_own",
  "gate_restored_enemy",
  "core_exposed_own",
  "core_exposed_enemy",
  "core_sealed_own",
  "core_sealed_enemy",
  "core_under_fire_own",
  "core_destroyed_own",
  "core_destroyed_enemy",
  "lane_top",
  "lane_bottom",
  "relay_captured_own",
  "relay_captured_enemy",
  "wrecker_spawned",
  "wrecker_taken_own",
  "wrecker_taken_enemy",
  "victory",
  "defeat",
];

export class MatchAudioBridge {
  private contactSounds: SoundRequest[] = [];
  private submittedSounds: SoundRequest[] = [];
  private presentingSounds: SoundRequest[] = [];

  /** Let the submitted contact pass through the compositor before starting its transient. */
  submittedFrame(): void {
    for (const sound of this.presentingSounds) this.host.audio.play(sound);
    this.presentingSounds.length = 0;
    const empty = this.presentingSounds;
    this.presentingSounds = this.submittedSounds;
    this.submittedSounds = this.contactSounds;
    this.contactSounds = empty;
  }
  private readonly host: MatchAudioHost;
  private readonly cues = new AudioCuesModel();
  private readonly cuesView: AudioCuesView;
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
  /** The sounds of the match are there (the announcer's rarer lines follow): the loading screen waits for this. */
  readonly loaded: Promise<void>;

  constructor(host: MatchAudioHost) {
    this.host = host;
    this.multiLane = host.match.map.lanes.length > 1;
    this.cuesView = new AudioCuesView(host.transients);
    host.audio.announcer.reset();
    host.audio.voices.reset();
    host.audio.setSubtitleListener((speaker, text, kind, dur) => {
      this.cues.pushSubtitle(this.host.audio.currentTime, speaker, text, kind, dur);
    });
    this.loaded = this.preloadMatch();
    host.audio.music("match");
  }

  private preloadMatch(): Promise<void> {
    const { audio, match, settings } = this.host;
    const voice = settings.announcer;
    const myFig = match.roster[match.seat]?.figure;
    const myLines = myFig ? Object.values(VOICE_LINES[myFig] ?? {}) : [];
    const otherLines = new Set<string>();
    for (const r of match.roster) {
      if (r.seat === match.seat) continue;
      for (const l of Object.values(VOICE_LINES[r.figure] ?? {})) otherLines.add(l);
    }
    const tier1Ann = TIER1_ANN.flatMap((ev) => ANNOUNCER_EVENTS[ev].variants.map((v) => `ann:${voice}/${v.file}`));
    const rosterAtkCues = new Set<string>();
    for (const r of match.roster) {
      for (const cue of figureAttackVariants(r.figure)) rosterAtkCues.add(cue);
      const hitCue = figureHitCue(r.figure);
      if (hitCue) rosterAtkCues.add(hitCue);
    }
    const tier1Sfx = [...TIER1_SFX, ...rosterAtkCues];
    const restSfx = Object.keys(SOUNDS).filter((id) => !tier1Sfx.includes(id));
    const restAnn = (Object.keys(ANNOUNCER_EVENTS) as AnnouncerEvent[])
      .filter((ev) => !TIER1_ANN.includes(ev))
      .flatMap((ev) => ANNOUNCER_EVENTS[ev].variants.map((v) => `ann:${voice}/${v.file}`));
    const loaded = audio.preloadTiers([
      [...tier1Sfx, "music:match_base", ...myLines, ...tier1Ann],
      [...restSfx, "music:match_objective", "music:match_core", ...otherLines],
    ]);
    void loaded.then(() => audio.preloadTiers([restAnn]));
    return loaded;
  }

  /** Called when the own Operative's predicted attack fires (immediate responsive audio). */
  onOwnAttack(x: number, y: number, attackRange: number, targetId: number | null, meleeOverride?: boolean): void {
    const melee = meleeOverride ?? attackRange <= 3.0;
    const myFig = this.host.match.roster[this.host.match.seat]?.figure ?? null;
    for (const r of operativeAttackSounds(myFig, melee, true, { x, y })) this.host.audio.play(r);
    if (targetId !== null && this.isEnemyOperative(targetId)) this.say(this.host.match.seat, "beforeHit");
  }

  /** Called when the own Operative's predicted Program cast fires. */
  onOwnCast(info: ProgramInfo, x: number, y: number, targetId: number | null): void {
    // Recall / Uplink channels are scored by the dedicated rising channel loop, break, depart, and arrive cues.
    if (info.recall) return;
    const meta = this.programMeta(info, true);
    this.host.audio.play({ id: castSoundOf(meta, info.look), x, y, gain: 1.08, boost: 4, bus: "protected", ownCast: true, tier: "own", panScale: 0.25, duck: "program" });
    const figCue = figureAttackCue(this.host.match.roster[this.host.match.seat]?.figure);
    if (figCue) this.host.audio.play({ id: figCue, x, y, gain: 0.24, boost: 1, ownCast: true, tier: "own", panScale: 0.25 });
    if (targetId !== null && this.isEnemyOperative(targetId)) this.say(this.host.match.seat, "beforeHit");
  }

  /** Called on the exact frame a falling Wrecker mech hits the ground (Stage 2 chassis impact + delayed announcement). */
  onWreckerLanding(x: number, y: number): void {
    this.host.audio.play({ id: "wrecker_ground_impact", x, y, boost: 4, bus: "protected", tier: "own", duck: "threat" });
    const pending = this.pendingWreckerAnn;
    if (pending) {
      window.clearTimeout(pending.fallbackTimer);
      this.pendingWreckerAnn = null;
      this.host.audio.announce(pending.event, { lane: pending.lane, delaySec: 0.42 });
    }
  }

  /** Called when a fallen Wrecker carcass powers down and despawns. */
  onWreckerDespawn(x: number, y: number): void {
    this.host.audio.play({ id: "wrecker_despawn", x, y, tier: "own" });
  }

  /**
   * Drives the rising Uplink channel loop (pitch & pulse cadence climb with rules progress 0..1) and fires
   * break, departure, and base-pad arrival cues for own, allied, and visible enemy Operatives.
   */
  syncUplink(channels: readonly ActiveUplinkChannel[], transitions: readonly UplinkTransition[]): void {
    const audio = this.host.audio;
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
      audio.setMusicContext({ uplinkChannel: lead.own });
      audio.loop("uplink_channel_loop", { x: lead.x, y: lead.y }, {
        rate: 0.86 + 0.68 * p,
        gain: lead.own ? 0.84 + 0.36 * p : 0.62 + 0.28 * p,
        tau: 0.035,
        unplaced: lead.own,
      });
    } else {
      audio.setMusicContext({ uplinkChannel: false });
      audio.loop("uplink_channel_loop", null, { tau: 0.03 });
    }

    for (const tr of transitions) {
      if (tr.kind === "break") {
        audio.play({
          id: "uplink_break",
          ...(tr.own ? {} : { x: tr.x, y: tr.y }),
          gain: tr.own ? 1.08 : 0.82,
          boost: tr.own ? 5 : 1,
          bus: tr.own ? "protected" : "sfx",
          duck: tr.own ? "interrupt" : "none",
        });
      } else if (tr.kind === "depart") {
        audio.play({
          id: "uplink_depart",
          ...(tr.own ? {} : { x: tr.x, y: tr.y }),
          gain: tr.own ? 1.0 : 0.88,
          boost: tr.own ? 3 : 1,
          bus: tr.own ? "protected" : "sfx",
        });
      } else if (tr.kind === "arrive") {
        audio.play({
          id: "uplink_arrive",
          ...(tr.own ? {} : { x: tr.x, y: tr.y }),
          gain: tr.own ? 1.0 : 0.78,
          boost: tr.own ? 3 : 0,
          bus: tr.own ? "protected" : "sfx",
          // Stagger arrival slightly behind departure so the pull-up snap and base-pad touchdown read as a crisp 1-2 beat.
          delay: tr.own ? 0.14 : 0.10,
        });
        if (tr.own && !this.endSounded) {
          const now = audio.currentTime;
          this.fightTimes.length = 0;
          this.musicDir.resetToBase(now);
          audio.setMusicIntensity("base");
          audio.setMusicContext({ safeBase: true, dead: false });
        }
      }
    }
  }

  /** Called immediately on purchase / quote / insufficient Credits UI events. */
  onShopEvent(kind: "purchase" | "quote_ok" | "insufficient"): void {
    if (kind === "purchase") {
      this.host.audio.play({ id: "ui_purchase" });
      this.say(this.host.match.seat, "buying");
    } else if (kind === "quote_ok") {
      this.host.audio.play({ id: "ui_quote" });
    } else {
      this.host.audio.play({ id: "ui_insufficient" });
    }
  }

  /** Uses the immediate own view, so the cue, camera, calm base bed, and pad accent share the exact same respawn frame. */
  onOwnRespawn(): void {
    const audio = this.host.audio;
    const now = audio.currentTime;
    this.lowIntegritySaid = false;
    this.fightTimes.length = 0;
    if (!this.endSounded) {
      this.musicDir.resetToBase(now);
      audio.setMusicIntensity("base");
      audio.setMusicContext({ safeBase: true, dead: false });
    }
    audio.play({ id: "op_respawn" });
  }

  /** Observes each raw view snapshot (unit info cache, horn trigger, private immediate events). */
  onView(view: PlayerView): void {
    this.latestView = view;
    for (const e of view.entities) {
      this.unitInfo.set(e.id, { kind: e.kind, subtype: e.subtype, x: e.x, y: e.y, team: e.team, maxIntegrity: e.maxIntegrity, integrity: e.integrity });
    }
    for (const st of view.structures) {
      this.unitInfo.set(st.id, { kind: "structure", subtype: st.kind, x: st.x, y: st.y, team: st.team, maxIntegrity: st.maxIntegrity, integrity: st.integrity ?? undefined });
    }
    if (this.unitInfo.size > 600) this.unitInfo.delete(this.unitInfo.keys().next().value as number);

    if (!this.hornPlayed) {
      this.hornPlayed = true;
      this.startAt = this.host.audio.currentTime;
      void this.host.audio.preload(["match_start_horn"]).then(() => this.host.audio.stinger("match_start_horn"));
    }

    for (const ev of view.events) {
      if (ev.type === "lastHit") {
        this.host.audio.play({ id: ev.denied ? "confirm_deny" : "confirm_lasthit" });
      } else if (ev.type === "wave" && ev.wave === 1) {
        this.host.audio.announce("first_wave");
      }
    }
  }

  /** Processes a kill event at render time: private confirm, announcer streak/multi, Operative lines. */
  onKill(ev: Extract<ViewEvent, { type: "kill" }>, myTeam: TeamName): void {
    const me = this.host.match.seat;
    const now = this.host.audio.currentTime;
    if (ev.killerSeat === me) this.host.audio.play({ id: "confirm_kill" });
    else if (ev.assistSeats.includes(me)) this.host.audio.play({ id: "confirm_assist" });

    const teamOf = (s: number): string | undefined => this.host.match.roster[s]?.team;
    const calls = this.streaks.onKill(now, ev.killerSeat, ev.victimSeat, me, myTeam, teamOf);
    for (const c of calls) this.host.audio.announce(c);

    // The figures' lines wait in the speech channel behind the announcer's call on the same kill.
    for (const l of killLines(ev.killerSeat, ev.victimSeat, me, teamOf, this.host.settings.moreLines)) this.say(l.seat, l.occasion);
  }

  /** Processes one world event at render time (combat hits, casts, deaths, heals, pickups, structures). */
  onEvent(ev: ViewEvent, selfId: number, myTeam: TeamName, shownAlready: boolean): void {
    const audio = this.host.audio;
    if (ev.type === "objective") this.handleObjective(ev, myTeam);
    const selfView = this.latestView?.self;
    const selfIntegrityRatio = selfView && selfView.maxIntegrity > 0 ? selfView.integrity / selfView.maxIntegrity : 1;
    const ctx = {
      unit: (id: number | null) => {
        if (id === null) return null;
        const info = this.unitInfo.get(id);
        const p = this.host.lastPos(id);
        return info ? (p ? { ...info, x: p.x, y: p.y, maxIntegrity: p.maxIntegrity ?? info.maxIntegrity } : info) : null;
      },
      selfId,
      myTeam,
      selfIntegrityRatio,
      look: (caster: number | null, program: string | null) => this.host.lookOf(caster, program),
      castMeta: (caster: number | null, program: string | null) => this.castMetaOf(caster, program, myTeam),
      figureOf: (unitId: number | null) => {
        const seat = this.host.seatOfEntity(unitId);
        return seat >= 0 ? (this.host.match.roster[seat]?.figure ?? null) : null;
      },
      isMelee: (attackerId: number, targetId?: number | null) => {
        if (targetId !== undefined && targetId !== null) {
          const a = this.host.lastPos(attackerId) ?? this.unitInfo.get(attackerId);
          const t = this.host.lastPos(targetId) ?? this.unitInfo.get(targetId);
          if (a && t && Math.hypot(t.x - a.x, t.y - a.y) <= 2.3) return true;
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
      for (const r of eventSounds(ev as SoundEvent, ctx)) {
        if (ev.type === "damage") this.contactSounds.push(r);
        else audio.play(r);
      }
    }

    if (ev.type === "attack") {
      const a = this.unitInfo.get(ev.attacker);
      if (a?.kind === "neutral" && a.subtype === "hounds") audio.play({ id: "hound_growl", x: a.x, y: a.y });
      if (a?.kind === "neutral" && a.subtype === "vendor") audio.play({ id: "vendor_rattle", x: a.x, y: a.y });
    }

    if (ev.type === "damage") {
      const target = this.unitInfo.get(ev.target);
      const attacker = ev.attacker !== null ? this.unitInfo.get(ev.attacker) : null;
      if (target?.kind === "operative" && attacker?.kind === "operative") {
        this.fightTimes.push(audio.currentTime);
      }
      if (target?.kind === "structure" && (target.subtype === "outer" || target.subtype === "middle" || target.subtype === "gate")) {
        this.lastStructureFightAt = audio.currentTime;
      }
      if (target?.kind === "structure" && target.subtype === "core" && target.team === myTeam) {
        this.lastCoreFireAt = audio.currentTime;
        audio.announce("core_under_fire_own");
        this.cues.pushEdgeCue(audio.currentTime, { x: target.x, y: target.y }, this.listenX, this.listenY, "CORE UNDER FIRE", "danger", 2.2);
      }
      if (ev.target === selfId) {
        if (ev.attacker === null && ev.sourceKind !== "world") {
          this.say(this.host.match.seat, "fogHit");
          // Fog safety: attacker is null -> pass null source so directional cue stays centered and never leaks!
          if ((ev.sourceKind === "basicAttack" || ev.sourceKind === "program") && ev.amount >= 25 && audio.currentTime - this.lastAmbushCueAt >= 4.0) {
            this.lastAmbushCueAt = audio.currentTime;
            this.cues.pushEdgeCue(audio.currentTime, null, this.listenX, this.listenY, "UNSEEN HIT", "warn", 1.3);
          }
        } else if (attacker?.kind === "operative") {
          this.say(this.host.match.seat, "hitTaken");
        }
      } else if (ev.attacker === selfId && ev.program && this.isEnemyOperative(ev.target)) {
        const info = this.host.infoOf(this.host.match.seat, ev.program);
        if (info?.shape.kind === "line") this.say(this.host.match.seat, "skillshotHit");
      }
    }

    if (ev.type === "structure") {
      this.handleStructureEvent(ev, myTeam);
    }
  }

  private handleStructureEvent(ev: Extract<ViewEvent, { type: "structure" }>, myTeam: TeamName): void {
    const st = this.latestView?.structures.find((x) => x.id === ev.structure);
    if (!st) return;
    const own = st.team === myTeam;
    const laneTag = this.multiLane && (st.lane === "top" || st.lane === "bottom") ? st.lane : null;
    if (st.kind === "core" && ev.change === "destroyed") {
      // Let the Core explosion peak clear for 0.42 s before speaking so boom never crowds the voice onset.
      this.host.audio.announce(own ? "core_destroyed_own" : "core_destroyed_enemy", { delaySec: 0.42 });
      return;
    }
    if (st.kind === "gate") {
      if (ev.change === "down") {
        const core = this.latestView?.structures.find((x) => x.kind === "core" && x.team === st.team);
        const coreNewlyOpen = core ? !(this.coreVulnerable.get(core.id) ?? false) : false;
        this.host.audio.announce(own ? "gate_down_own" : "gate_down_enemy", {
          lane: laneTag,
          coreFollowup: coreNewlyOpen ? (own ? "core_exposed_own" : "core_exposed_enemy") : null,
          delaySec: 0.36,
        });
      } else if (ev.change === "restored") {
        this.host.audio.announce(own ? "gate_restored_own" : "gate_restored_enemy", { lane: laneTag });
      }
      return;
    }
    if (ev.change === "destroyed" && (st.kind === "outer" || st.kind === "middle")) {
      this.host.audio.announce(own ? "node_lost_own" : "node_destroyed_enemy", { lane: laneTag, delaySec: 0.34 });
      if (!own) this.say(this.host.match.seat, "nodeDestroyed");
    }
  }

  private handleObjective(ev: Extract<ViewEvent, { type: "objective" }>, myTeam: TeamName): void {
    const audio = this.host.audio;
    const own = ev.team === myTeam;
    const laneTag = this.multiLane && (ev.lane === "top" || ev.lane === "bottom") ? ev.lane : null;
    const relayPos = this.host.match.map.objectives.find((o) => o.type === "relay");
    const pitPos = this.host.match.map.objectives.find((o) => o.type === "wrecker");
    if (ev.objective === "relay" && ev.change === "captured" && ev.team) {
      audio.announce(own ? "relay_captured_own" : "relay_captured_enemy", { delaySec: 0.24 });
      if (relayPos) this.cues.pushEdgeCue(audio.currentTime, relayPos, this.listenX, this.listenY, own ? "RELAY SECURED" : "ENEMY RELAY", "objective", 2.0);
    } else if (ev.objective === "wrecker" && ev.change === "spawned") {
      audio.announce("wrecker_spawned");
      if (pitPos) this.cues.pushEdgeCue(audio.currentTime, pitPos, this.listenX, this.listenY, "WRECKER UP", "objective", 2.2);
    } else if (ev.objective === "wrecker" && ev.change === "taken" && ev.team) {
      // Wait for the Wrecker's two-stage collapse & ground landing (onWreckerLanding), with a fog-safe 1.68 s fallback.
      const annEv: "wrecker_taken_own" | "wrecker_taken_enemy" = own ? "wrecker_taken_own" : "wrecker_taken_enemy";
      if (this.pendingWreckerAnn) window.clearTimeout(this.pendingWreckerAnn.fallbackTimer);
      const fallbackTimer = window.setTimeout(() => {
        if (!this.pendingWreckerAnn) return;
        const p = this.pendingWreckerAnn;
        this.pendingWreckerAnn = null;
        audio.announce(p.event, { lane: p.lane });
      }, 1680);
      this.pendingWreckerAnn = { event: annEv, lane: laneTag, fallbackTimer };
    }
  }

  /** Per-frame update: ear position, walking loops, warnings, CC, objectives, adaptive music, accessibility cues. */
  onFrame(
    view: PlayerView,
    shown: PlayerView,
    states: EntityState[],
    renderTick: number,
    worldState: WorldState | null,
    listenX: number,
    listenY: number,
    zoomScale: number,
  ): void {
    const audio = this.host.audio;
    const now = audio.currentTime;
    this.listenX = listenX;
    this.listenY = listenY;
    audio.listen(listenX, listenY, zoomScale);
    audio.pumpSpeech();

    // Walking loops for nearest moving Drones and seen disc swarm.
    const near: Record<string, { x: number; y: number; d: number } | null> = {
      drone_melee_move_loop: null,
      drone_ranged_move_loop: null,
      drone_siege_move_loop: null,
      swarm_hum_loop: null,
    };
    for (const s of states) {
      const e = s.e;
      let id: string | null = null;
      if (e.kind === "drone" && e.moveSpeed > 0 && (s.dx !== 0 || s.dy !== 0)) {
        id = e.subtype === "ranged" ? "drone_ranged_move_loop" : e.subtype === "siege" ? "drone_siege_move_loop" : "drone_melee_move_loop";
      } else if (e.kind === "neutral" && e.subtype === "discs") {
        id = "swarm_hum_loop";
      }
      if (!id) continue;
      const d = Math.hypot(s.x - listenX, s.y - listenY);
      const cur = near[id];
      if (!cur || d < cur.d) near[id] = { x: s.x, y: s.y, d };
    }
    for (const [id, at] of Object.entries(near)) audio.loop(id, at);

    // Wrecker / mech heavy steps (~0.62 s cadence).
    const stepMs = performance.now();
    if (stepMs - this.lastStepMs > 620) {
      let step: { x: number; y: number; d: number } | null = null;
      for (const s of states) {
        const e = s.e;
        if (e.subtype !== "wrecker" || (e.kind !== "drone" && e.kind !== "neutral") || (s.dx === 0 && s.dy === 0)) continue;
        const d = Math.hypot(s.x - listenX, s.y - listenY);
        if (!step || d < step.d) step = { x: s.x, y: s.y, d };
      }
      if (step) {
        audio.play({ id: "wrecker_step", x: step.x, y: step.y });
        this.lastStepMs = stepMs;
      }
    }

    // Zones & ground telegraphs (with warning sound on appearance + landing detonation).
    const live = new Set<number>();
    for (const z of shown.zones) {
      live.add(z.id);
      if (z.kind === "telegraph") {
        if (!this.telegraphs.has(z.id)) {
          audio.play({ id: "prog_circle_warn", x: z.x, y: z.y, boost: z.team !== view.team ? 1 : 0 });
          if (z.team !== view.team) this.cues.pushEdgeCue(now, { x: z.x, y: z.y }, listenX, listenY, "INCOMING AREA", "warn", 1.3);
        }
        this.telegraphs.set(z.id, { x: z.x, y: z.y, look: this.host.lookOf(z.sourceId, z.program), seen: renderTick });
        continue;
      }
      if (z.kind === "zone" && !this.heardZones.has(z.id) && !z.follows) {
        this.heardZones.add(z.id);
        audio.play({ id: areaSound(this.host.lookOf(z.sourceId, z.program)), x: z.x, y: z.y, duck: "program" });
      }
    }
    for (const [id, t] of this.telegraphs) {
      if (live.has(id)) continue;
      this.telegraphs.delete(id);
      if (renderTick - t.seen < 6) audio.play({ id: areaSound(t.look), x: t.x, y: t.y, duck: "program" });
    }
    if (this.heardZones.size > 300) this.heardZones.clear();

    // Structures: lock-on warning, Core exposed/sealed transitions, Core stages & alarm, Gate recharge.
    let anyCoreExposed = false;
    let ownCoreExposed = false;
    for (const st of shown.structures) {
      const locked = st.team !== view.team && st.status === "up" && st.targetId !== null && st.targetId === view.self.id;
      if (locked && !this.lockedBy.has(st.id)) {
        audio.play({ id: "structure_target_warning" });
        // Persistent STRUCTURE LOCK threat badge already indicates lock-on; never stack a duplicate TOWER LOCK pill.
      }
      if (locked) this.lockedBy.add(st.id);
      else this.lockedBy.delete(st.id);

      if (st.kind === "core") {
        const wasVuln = this.coreVulnerable.get(st.id);
        if (wasVuln !== undefined && wasVuln !== st.vulnerable && st.status === "up") {
          const own = st.team === view.team;
          if (st.vulnerable) {
            audio.play({ id: own ? "obj_core_exposed_own" : "obj_core_exposed_enemy" });
          } else {
            audio.announce(own ? "core_sealed_own" : "core_sealed_enemy");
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
          if (stage > was && stage < 4) audio.play({ id: "core_damage_stage", x: st.x, y: st.y });
          if (stage > was && st.team === view.team && renderTick - this.lastCoreAlarmTick > 240) {
            audio.play({ id: "core_alarm" });
            this.lastCoreAlarmTick = renderTick;
          }
          this.coreStage.set(st.id, stage);
        }
      }
      if (st.kind === "gate" && st.status === "down" && st.backOnlineTick !== null) {
        const left = (st.backOnlineTick - renderTick) / this.host.match.tickRate;
        if (left > 0 && left < 4.3 && !this.gateWhine.has(st.id)) {
          this.gateWhine.add(st.id);
          audio.play({ id: "gate_recharge", x: st.x, y: st.y });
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
      audio.play({ id: "prog_cc_hit", bus: "protected" });
    }
    this.prevDisabled = disabled;
    this.prevRooted = rooted;

    // Relay state: open call, own-holder contested call (fog-safe!), capture progress ticks.
    const relay = worldState?.relay;
    if (relay) {
      if (this.prevRelayUp === false && relay.up) audio.announce("relay_open");
      this.prevRelayUp = relay.up;
      if (this.relayContest.update(relay, view.team)) {
        audio.announce("relay_contested_own");
        this.cues.pushEdgeCue(now, { x: relay.x, y: relay.y }, listenX, listenY, "RELAY CONTESTED", "warn", 2.0);
      }
      if (relay.visible && relay.capturing === view.team && relay.progress !== null) {
        const step = Math.floor(relay.progress * 6);
        if (step > this.prevRelayTickStep && step < 6) audio.play({ id: "obj_relay_tick", x: relay.x, y: relay.y });
        this.prevRelayTickStep = step;
      } else {
        this.prevRelayTickStep = 0;
      }
    }

    // Match start announcer & own Operative start line (timed cleanly after horn decay; skipped if match is ending).
    if (!this.startAnnQueued && this.hornPlayed && !this.endSounded && view.winner === null && now - this.startAt >= 2.15) {
      this.startAnnQueued = true;
      audio.announce("match_start");
    }
    if (!this.startVoiceDone && this.startAnnQueued && !this.endSounded && view.winner === null && now - this.startAt >= 3.8 && !audio.announcer.isBusy(now)) {
      const go = this.say(this.host.match.seat, "matchStart");
      if (go || now - this.startAt > 8.5) this.startVoiceDone = true;
    }

    // Low-health warning pulse + Operative lowIntegrity line below 30% Integrity.
    if (view.self.alive && view.self.maxIntegrity > 0 && view.self.integrity / view.self.maxIntegrity < 0.30) {
      if (now - this.lastLowPulseAt >= 2.8) {
        this.lastLowPulseAt = now;
        audio.play({ id: "low_health_pulse" });
      }
      if (!this.lowIntegritySaid) {
        this.lowIntegritySaid = true;
        this.say(this.host.match.seat, "lowIntegrity");
      }
    }

    // Adaptive match music transitions: death pulls back immediately, safe base enters calm sanctuary bed on respawn/Uplink
    // even while a Core is exposed (unless own Core is actively under fire), lane/Core drive resumes on base exit.
    while (this.fightTimes.length > 0 && now - this.fightTimes[0] > 4.0) this.fightTimes.shift();
    const recentOps = this.fightTimes.filter((t) => now - t <= 2.2).length;
    audio.setCrowdDensity(Math.min(1, Math.max(0, (recentOps - 2) / 7)));
    const dead = !view.self.alive;
    const ownBase = this.host.match.map.bases.find((b) => b.team === view.team);
    const selfPos = this.host.lastPos(view.self.id) ?? (selfEnt ? { x: selfEnt.x, y: selfEnt.y } : undefined);
    const inOwnBase = Boolean(ownBase && selfPos && Math.hypot(selfPos.x - ownBase.x, selfPos.y - ownBase.y) <= ownBase.r);
    const safeInBase = Boolean(inOwnBase && view.self.alive && now - this.lastCoreFireAt > 3.0);
    audio.setMusicContext({ safeBase: safeInBase, dead });
    if (!this.endSounded) {
      const objActive = Boolean(
        (relay && relay.capturing !== null) ||
        (worldState?.wrecker && (worldState.wrecker.up || worldState.wrecker.seen !== null)) ||
        (worldState && worldState.mechs.length > 0) ||
        now - this.lastStructureFightAt < 5.0,
      );
      const nextIntensity = this.musicDir.update(now, {
        coreExposed: anyCoreExposed || now - this.lastCoreFireAt < 6.0,
        objectiveActive: objActive,
        heavyFight: this.fightTimes.length >= 3,
        inSafeBase: safeInBase,
        dead,
      });
      if (nextIntensity) audio.setMusicIntensity(nextIntensity);
    }

    // Clean match-end choreography: keep full multi-stage core_destroyed playing -> 1.35 s breath -> cyber-noir stinger -> announcer.
    if (view.winner !== null && !this.endSounded) {
      this.endSounded = true;
      this.cues.clearCombatCues();
      audio.stopWorld(true, new Set(["core_destroyed"]));
      const won = view.winner === view.team;
      const draw = view.winner === "draw";
      audio.stinger(won ? "victory" : "defeat", 1.35);
      audio.announce(draw ? "draw" : won ? "victory" : "defeat", { delaySec: 2.15 });
      if (won) {
        window.setTimeout(() => this.say(this.host.match.seat, "victory"), 4100);
      }
    }

    // Sync accessibility HUD overlay (subtitles + persistent threats + fog-safe edge cues).
    if (this.endSounded) {
      this.cues.clearCombatCues();
    } else {
      this.cues.setThreats({
        structureLock: this.lockedBy.size > 0,
        coreUnderFire: now - this.lastCoreFireAt < 5.0,
        coreExposed: ownCoreExposed,
        hardControl: disabled ? "stunned" : rooted ? "rooted" : null,
      });
    }
    this.cuesView.sync(this.cues.presentation(now, this.host.settings));
  }

  private say(seat: number, occasion: VoiceOccasion) {
    const fig = this.host.match.roster[seat]?.figure;
    if (!fig || !speaksOn(occasion, this.host.settings.moreLines)) return null;
    const own = seat === this.host.match.seat;
    let at: { x: number; y: number } | null = null;
    if (!own) {
      const e = this.latestView?.entities.find((x) => x.kind === "operative" && x.seat === seat);
      const p = e ? this.host.lastPos(e.id) : undefined;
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
    return this.host.audio.say(fig, occasion, prio, at);
  }

  private isEnemyOperative(id: number): boolean {
    const u = this.unitInfo.get(id);
    return Boolean(u && u.kind === "operative" && u.team !== this.host.match.team);
  }

  private programMeta(info: ProgramInfo, ally: boolean): CastMeta {
    const { hasShield, hasHeal } = defensiveFlagsOf(info.prog.nodes);
    return {
      shape: info.shape.kind,
      blink: info.shape.kind === "move" ? info.shape.blink : false,
      ally,
      look: info.look,
      hasShield,
      hasHeal,
      recall: info.recall,
    };
  }

  private castMetaOf(casterId: number | null, program: string | null, myTeam: TeamName): CastMeta | null {
    if (casterId === null || !program) return null;
    const seat = this.host.seatOfEntity(casterId);
    if (seat < 0) return null;
    const info = this.host.infoOf(seat, program);
    if (!info) return null;
    const ally = this.host.match.roster[seat]?.team === myTeam;
    return this.programMeta(info, ally);
  }

  dispose(): void {
    if (this.pendingWreckerAnn) {
      window.clearTimeout(this.pendingWreckerAnn.fallbackTimer);
      this.pendingWreckerAnn = null;
    }
    this.host.audio.setSubtitleListener(null);
    this.host.audio.stopWorld(false);
    this.cues.clear();
    this.cuesView.dispose();
  }
}
