// Browser Web Audio engine: 6 buses (protected, sfx, bed, music, announcer, voice) -> mono downmix -> master ->
// safety limiter -> destination. Coordinates sidechain ducking, one speech channel for announcer and Operatives, subtitles.
import type { Settings } from "../settings.ts";
import { AnnouncerQueue, type AnnouncerEvent, type AnnouncerPlay } from "./announcerModel.ts";
import { SoundBank } from "./bank.ts";
import { crowdTrimGains, computeBusGains, dbToGain, incomingDuckGain, spatialize, type AudioBus } from "./mixModel.ts";
import type { MatchMusicIntensity } from "./musicDirector.ts";
import { MusicPlayer, type MusicMode } from "./musicPlayer.ts";
import type { AnnouncerVoice } from "./settingsModel.ts";
import { SOUNDS, VOICE_STALE, VoiceDirector, VoicePool, type ImpactDuck, type SoundRequest, type VoiceGo, type VoiceOccasion } from "./soundMap.ts";
import { callAfterEnd, effectAfterEnd, lineAfterEnd } from "./matchEnd.ts";
import { SpeechChannel, type SpeechEvent } from "./speechChannel.ts";

/** Effects at once (20 routine + 4 reserved threat/protected slots). */
export const POOL_SIZE = 24;

export interface AudioUrls {
  sfx: Record<string, string>;
  music: Record<string, string>;
  voices: Record<string, string>;
  announcer?: Record<string, string>;
}

export type MusicTrack = MusicMode;

export interface SubtitleCallback {
  (speaker: string, text: string, kind: "announcer" | "voice", durationSec: number): void;
}

interface Playing {
  id: string;
  src: AudioBufferSourceNode;
  gain: GainNode;
}

interface LoopVoice {
  src: AudioBufferSourceNode;
  gain: GainNode;
  pan: StereoPannerNode;
  silent: boolean;
}

export interface AudioReport {
  unlocked: boolean;
  state: string;
  preset: string;
  announcerVoice: AnnouncerVoice;
  mono: boolean;
  bytes: Record<string, number>;
  files: number;
  failed: string[];
  fetchMs: number;
  played: Record<string, number>;
  pool: VoicePool["stats"];
  voice: VoiceDirector["stats"];
  announcer: AnnouncerQueue["stats"];
  lines: { line: string; at: number }[];
  speech: SpeechEvent[];
  announcements: { event: string; file: string; at: number }[];
  music: string | null;
  musicIntensity: MatchMusicIntensity;
}

export class AudioEngine {
  private ctx: AudioContext | null = null;
  private master: GainNode | null = null;
  private limiter: DynamicsCompressorNode | null = null;
  private monoNode: GainNode | null = null;
  private buses: Record<AudioBus, GainNode> | null = null;
  private ownCastBus: GainNode | null = null;
  private incomingBus: GainNode | null = null;
  private crowdBusIn: BiquadFilterNode | null = null;
  private crowdBusGain: GainNode | null = null;
  private ambientBusIn: BiquadFilterNode | null = null;
  private ambientBusGain: GainNode | null = null;
  private readonly bank: SoundBank<AudioBuffer>;
  private readonly musicPlayer: MusicPlayer;
  private readonly pool = new VoicePool(POOL_SIZE, 4);
  readonly voices = new VoiceDirector(6.5);
  readonly announcer = new AnnouncerQueue();
  private readonly speech = new SpeechChannel<{ go: VoiceGo; buf: AudioBuffer; at: { x: number; y: number } | null }>();
  private readonly playing = new Map<number, Playing>();
  private readonly loops = new Map<string, LoopVoice>();
  private listenX = 0;
  private listenY = 0;
  private zoomScale = 1;
  private settings: Settings;
  private musicWanted: MusicTrack = null;
  private line: { src: AudioBufferSourceNode; gain: GainNode; id: string } | null = null;
  private voiceSubTimer: number | null = null;
  private annSrc: { src: AudioBufferSourceNode; gain: GainNode } | null = null;
  private annFollowTimer: number | null = null;
  private readonly annDelayTimers = new Set<number>();
  private annSeq = 0;
  private threatUntil = 0;
  private threatTimer: number | null = null;
  private personalDuckUntil = 0;
  private heavyDuckUntil = 0;
  private programDuckUntil = 0;
  private incomingSkillshotDuckUntil = 0;
  private interruptDuckUntil = 0;
  private impactDuckTimer: number | null = null;
  private uplinkChannelActive = false;
  private matchOver = false;
  private safeBaseActive = false;
  private deadActive = false;
  private crowdDensity = 0;
  private readonly played: Record<string, number> = {};
  private readonly lines: { line: string; at: number }[] = [];
  private readonly announcements: { event: string; file: string; at: number }[] = [];
  private subtitleListener: SubtitleCallback | null = null;

  constructor(urls: AudioUrls, settings: Settings) {
    this.settings = settings;
    const all: Record<string, string> = { ...urls.sfx, ...urls.voices };
    for (const [k, v] of Object.entries(urls.music)) all[`music:${k}`] = v;
    for (const [k, v] of Object.entries(urls.announcer ?? {})) all[`ann:${k}`] = v;
    this.bank = new SoundBank<AudioBuffer>({
      urls: all,
      group: (id) => (id.startsWith("music:") ? "music" : id.startsWith("ann:") ? "announcer" : id in urls.voices ? "voice" : "sfx"),
      fetchBytes: async (url) => {
        const r = await fetch(url);
        if (!r.ok) throw new Error(`HTTP ${r.status}`);
        return r.arrayBuffer();
      },
    });
    this.musicPlayer = new MusicPlayer(this.bank, urls.music);
    const unlock = (): void => {
      this.unlock();
      window.removeEventListener("pointerdown", unlock, true);
      window.removeEventListener("keydown", unlock, true);
    };
    window.addEventListener("pointerdown", unlock, true);
    window.addEventListener("keydown", unlock, true);
  }

  get unlocked(): boolean {
    return this.ctx !== null;
  }

  get currentTime(): number {
    return this.ctx?.currentTime ?? performance.now() / 1000;
  }

  setSubtitleListener(fn: SubtitleCallback | null): void {
    this.subtitleListener = fn;
  }

  /** Creates the 6-bus + mono + master + safety-limiter Web Audio graph on first input. */
  unlock(): void {
    if (this.ctx) {
      if (this.ctx.state === "suspended") void this.ctx.resume();
      return;
    }
    const Ctx = window.AudioContext ?? (window as unknown as { webkitAudioContext?: typeof AudioContext }).webkitAudioContext;
    if (!Ctx) return;
    const ctx = new Ctx();
    this.ctx = ctx;

    const monoNode = ctx.createGain();
    const master = ctx.createGain();
    const limiter = ctx.createDynamicsCompressor();
    limiter.knee.value = 6;
    limiter.attack.value = 0.002;
    limiter.release.value = 0.12;
    // -1.2 dB output ceiling prevents inter-sample true peaks from exceeding -1.0 dBTP.
    const ceiling = ctx.createGain();
    ceiling.gain.value = dbToGain(-1.2);

    monoNode.connect(master).connect(limiter).connect(ceiling).connect(ctx.destination);
    this.monoNode = monoNode;
    this.master = master;
    this.limiter = limiter;

    const makeBus = (): GainNode => {
      const g = ctx.createGain();
      g.connect(monoNode);
      return g;
    };
    this.buses = {
      protected: makeBus(),
      sfx: makeBus(),
      bed: makeBus(),
      music: makeBus(),
      announcer: makeBus(),
      voice: makeBus(),
    };

    // Sub-bus for local player's own ability cast tails so incoming enemy skillshots briefly duck them (~3 dB for 160 ms).
    const ownCastBus = ctx.createGain();
    ownCastBus.gain.value = 1;
    ownCastBus.connect(this.buses.protected);
    this.ownCastBus = ownCastBus;

    // Sub-bus for local incoming-damage cues so announcer callouts, Operative speech, and interrupt alerts (uplink_break) stay unobstructed.
    const incomingBus = ctx.createGain();
    incomingBus.gain.value = 1;
    incomingBus.connect(this.buses.protected);
    this.incomingBus = incomingBus;

    // Threat-ranked crowd & ambient spectral recession sub-buses feeding sfxBus (soften 2-5 kHz clutter & free <200 Hz punch).
    const crowdHp = ctx.createBiquadFilter();
    crowdHp.type = "highpass";
    crowdHp.frequency.value = 190;
    const crowdShelf = ctx.createBiquadFilter();
    crowdShelf.type = "highshelf";
    crowdShelf.frequency.value = 2200;
    crowdShelf.gain.value = -5.5;
    const crowdGain = ctx.createGain();
    crowdGain.gain.value = crowdTrimGains(0).crowd;
    crowdHp.connect(crowdShelf).connect(crowdGain).connect(this.buses.sfx);
    this.crowdBusIn = crowdHp;
    this.crowdBusGain = crowdGain;

    const ambHp = ctx.createBiquadFilter();
    ambHp.type = "highpass";
    ambHp.frequency.value = 260;
    const ambLp = ctx.createBiquadFilter();
    ambLp.type = "lowpass";
    ambLp.frequency.value = 3400;
    const ambGain = ctx.createGain();
    ambGain.gain.value = crowdTrimGains(0).ambient;
    ambHp.connect(ambLp).connect(ambGain).connect(this.buses.sfx);
    this.ambientBusIn = ambHp;
    this.ambientBusGain = ambGain;

    this.bank.setDecoder((bytes) => ctx.decodeAudioData(bytes));
    this.apply(this.settings);
    const want = this.musicWanted;
    this.musicWanted = null;
    this.music(want);
  }

  /** Recomputes all bus gains, mono downmix, preset dynamics and active sidechain ducking. */
  apply(settings: Settings): void {
    this.settings = settings;
    if (!this.ctx || !this.master || !this.limiter || !this.monoNode || !this.buses) return;
    const t = this.ctx.currentTime;
    this.monoNode.channelCount = settings.monoAudio ? 1 : 2;
    this.monoNode.channelCountMode = settings.monoAudio ? "explicit" : "max";
    const heavyImpact = t < this.heavyDuckUntil;
    const personalImpact = t < this.personalDuckUntil;
    const programImpact = t < this.programDuckUntil;
    const incomingSkillshot = t < this.incomingSkillshotDuckUntil;
    const interruptActive = t < this.interruptDuckUntil;
    const duck = {
      threat: t < this.threatUntil,
      announcer: this.annSrc !== null,
      voice: this.line !== null,
      personalImpact,
      heavyImpact,
      programImpact,
      uplinkChannel: this.uplinkChannelActive,
      safeBase: this.safeBaseActive,
      dead: this.deadActive,
    };
    const gains = computeBusGains(settings, duck, this.musicPlayer.currentMode === "menu");
    this.master.gain.setTargetAtTime(gains.master, t, 0.025);
    this.limiter.threshold.setTargetAtTime(gains.limiterThresholdDb, t, 0.05);
    this.limiter.ratio.setTargetAtTime(gains.limiterRatio, t, 0.05);
    const fast = duck.threat || duck.announcer || personalImpact || heavyImpact || programImpact;
    const tau = fast ? 0.018 : 0.11;
    this.buses.protected.gain.setTargetAtTime(gains.protected, t, 0.02);
    this.ownCastBus?.gain.setTargetAtTime(incomingSkillshot ? dbToGain(-3.5) : 1, t, incomingSkillshot ? 0.012 : 0.065);
    const incGain = incomingDuckGain({ announcer: duck.announcer, voice: duck.voice, interrupt: interruptActive });
    this.incomingBus?.gain.setTargetAtTime(incGain, t, incGain < 0.99 ? 0.012 : 0.09);
    this.buses.sfx.gain.setTargetAtTime(gains.sfx, t, tau);
    this.buses.bed.gain.setTargetAtTime(gains.bed, t, tau);
    this.buses.music.gain.setTargetAtTime(gains.music, t, duck.dead ? 0.14 : duck.uplinkChannel ? 0.12 : tau);
    this.buses.announcer.gain.setTargetAtTime(gains.announcer, t, 0.02);
    this.buses.voice.gain.setTargetAtTime(gains.voice, t, personalImpact || heavyImpact ? 0.018 : 0.08);
    const trim = crowdTrimGains(this.crowdDensity);
    this.crowdBusGain?.gain.setTargetAtTime(trim.crowd, t, 0.14);
    this.ambientBusGain?.gain.setTargetAtTime(trim.ambient, t, 0.14);
    this.musicPlayer.setContext(this.ctx, {
      uplinkChannel: this.uplinkChannelActive,
      safeBase: this.safeBaseActive,
      dead: this.deadActive,
      heavyCarve: heavyImpact || programImpact || this.crowdDensity >= 0.45,
      programCarve: programImpact,
    });
  }

  /** Updates dynamic fight-crowd density (0..1) so non-player hits and waves recede in brawls. */
  setCrowdDensity(density: number): void {
    const next = Math.max(0, Math.min(1, density));
    if (Math.abs(next - this.crowdDensity) < 0.04) return;
    this.crowdDensity = next;
    this.apply(this.settings);
  }

  /** Updates continuous music-shaping states (Uplink channel ducking, safe-base relief, death pullback). */
  setMusicContext(opts: { uplinkChannel?: boolean; safeBase?: boolean; dead?: boolean }): void {
    const nextUplink = opts.uplinkChannel ?? this.uplinkChannelActive;
    const nextBase = opts.safeBase ?? this.safeBaseActive;
    const nextDead = opts.dead ?? this.deadActive;
    if (nextUplink === this.uplinkChannelActive && nextBase === this.safeBaseActive && nextDead === this.deadActive) return;
    this.uplinkChannelActive = nextUplink;
    this.safeBaseActive = nextBase;
    this.deadActive = nextDead;
    this.apply(this.settings);
  }

  hasPendingDelayedAnnouncements(): boolean {
    return this.annDelayTimers.size > 0;
  }

  preload(ids: string[]): Promise<unknown> {
    return Promise.all(ids.filter((id) => this.bank.has(id)).map((id) => this.bank.load(id)));
  }

  preloadTiers(tiers: readonly (readonly string[])[]): Promise<void> {
    return this.bank.preloadTiers(tiers);
  }

  /** Camera ear position and zoom scale (1.0 at reference zoom). */
  listen(x: number, y: number, zoomScale = 1): void {
    this.listenX = x;
    this.listenY = y;
    this.zoomScale = zoomScale;
  }

  private triggerThreatDuck(durationSec: number): void {
    const ctx = this.ctx;
    if (!ctx) return;
    const until = ctx.currentTime + Math.min(1.4, Math.max(0.35, durationSec));
    if (until > this.threatUntil) {
      this.threatUntil = until;
      this.voices.setThreatBusy(until);
      this.apply(this.settings);
      if (this.threatTimer !== null) window.clearTimeout(this.threatTimer);
      this.threatTimer = window.setTimeout(() => {
        this.threatTimer = null;
        this.apply(this.settings);
      }, Math.round((until - ctx.currentTime) * 1000) + 40);
    }
  }

  private triggerImpactDuck(kind: ImpactDuck, durationSec: number): void {
    if (kind === "none") return;
    if (kind === "threat") {
      this.triggerThreatDuck(durationSec);
      return;
    }
    const ctx = this.ctx;
    if (!ctx) return;
    const now = ctx.currentTime;
    if (kind === "interrupt") {
      this.interruptDuckUntil = Math.max(this.interruptDuckUntil, now + 0.52);
      this.triggerThreatDuck(Math.max(0.45, durationSec));
    } else if (kind === "program") {
      this.programDuckUntil = Math.max(this.programDuckUntil, now + 0.26);
    } else if (kind === "heavy") {
      this.heavyDuckUntil = Math.max(this.heavyDuckUntil, now + 0.30);
      this.personalDuckUntil = Math.max(this.personalDuckUntil, now + 0.30);
    } else if (kind === "incomingSkillshot") {
      this.incomingSkillshotDuckUntil = Math.max(this.incomingSkillshotDuckUntil, now + 0.16);
      this.heavyDuckUntil = Math.max(this.heavyDuckUntil, now + 0.20);
      this.personalDuckUntil = Math.max(this.personalDuckUntil, now + 0.20);
    } else {
      this.personalDuckUntil = Math.max(this.personalDuckUntil, now + 0.16);
    }
    this.apply(this.settings);
    const wakeAt = Math.max(
      this.personalDuckUntil,
      this.heavyDuckUntil,
      this.programDuckUntil,
      this.incomingSkillshotDuckUntil,
      this.interruptDuckUntil,
    );
    if (this.impactDuckTimer !== null) window.clearTimeout(this.impactDuckTimer);
    this.impactDuckTimer = window.setTimeout(() => {
      this.impactDuckTimer = null;
      this.apply(this.settings);
    }, Math.max(40, Math.round((wakeAt - ctx.currentTime) * 1000) + 30));
  }

  /** Plays a sound effect routed to its designated bus, subject to reserved-slot pool & group caps. */
  play(req: SoundRequest): void {
    const info = SOUNDS[req.id];
    const ctx = this.ctx;
    if (!info || !ctx || !this.buses || (this.matchOver && !effectAfterEnd(req.id))) return;
    const buf = this.bank.get(req.id);
    if (buf === undefined) {
      void this.bank.load(req.id);
      return;
    }
    if (buf === null) return;
    const where = spatialize(req.x, req.y, this.listenX, this.listenY, this.zoomScale, this.settings.monoAudio);
    if (where.gain <= 0.01) return;
    const now = ctx.currentTime;
    const priority = info.priority + (req.boost ?? 0);
    const d = this.pool.decide(now, req.id, priority, info, req.targetKey);
    if (!d.play) return;
    if (d.steal) this.stop(d.steal.key, 0.025);
    const src = ctx.createBufferSource();
    src.buffer = buf;
    if (req.rate !== undefined && Number.isFinite(req.rate) && req.rate > 0.25 && req.rate < 4) {
      src.playbackRate.value = req.rate;
    }
    const gain = ctx.createGain();
    gain.gain.value = info.gain * (req.gain ?? 1) * where.gain;
    const pan = ctx.createStereoPanner();
    pan.pan.value = where.pan * (req.panScale ?? 1);
    const busName = req.bus ?? info.bus;
    let dest: AudioNode = this.buses[busName];
    if (req.incoming && this.incomingBus && busName === "protected") {
      dest = this.incomingBus;
    } else if (req.ownCast && this.ownCastBus && busName === "protected") {
      dest = this.ownCastBus;
    } else if (busName === "sfx") {
      if (req.tier === "ambient" && this.ambientBusIn) dest = this.ambientBusIn;
      else if (req.tier === "crowd" && this.crowdBusIn) dest = this.crowdBusIn;
    }
    if (req.filterTiltDb && Math.abs(req.filterTiltDb) > 0.05) {
      const tilt = ctx.createBiquadFilter();
      tilt.type = "highshelf";
      tilt.frequency.value = 2400;
      tilt.gain.value = req.filterTiltDb;
      src.connect(tilt).connect(gain).connect(pan).connect(dest);
    } else {
      src.connect(gain).connect(pan).connect(dest);
    }
    const key = this.pool.start(now, req.id, priority, buf.duration / (req.rate ?? 1), d.steal, info.capGroup ?? null, req.targetKey);
    this.playing.set(key, { id: req.id, src, gain });
    src.onended = () => this.playing.delete(key);
    src.start(now + Math.max(0, req.delay ?? 0));
    this.played[req.id] = (this.played[req.id] ?? 0) + 1;
    const duckKind: ImpactDuck = req.duck ?? info.duck;
    if (duckKind !== "none") this.triggerImpactDuck(duckKind, buf.duration);
  }

  private stop(key: number, fade: number): void {
    const p = this.playing.get(key);
    const ctx = this.ctx;
    if (!p || !ctx) return;
    p.gain.gain.setTargetAtTime(0, ctx.currentTime, fade / 3);
    try {
      p.src.stop(ctx.currentTime + fade);
    } catch {
      // already stopped
    }
    this.playing.delete(key);
  }

  /** Positional continuous loop routed to its configured bus (bedBus for drones/swarms, sfxBus for Uplink). */
  loop(id: string, at: { x: number; y: number } | null, opts?: { rate?: number; gain?: number; tau?: number; unplaced?: boolean }): void {
    const ctx = this.ctx;
    if (!ctx || !this.buses || this.matchOver) return;
    let v = this.loops.get(id);
    if (!v) {
      if (!at) return;
      const buf = this.bank.get(id);
      if (buf === undefined) {
        void this.bank.load(id);
        return;
      }
      if (buf === null) return;
      const src = ctx.createBufferSource();
      src.buffer = buf;
      src.loop = true;
      if (opts?.rate !== undefined) src.playbackRate.value = opts.rate;
      const gain = ctx.createGain();
      gain.gain.value = 0;
      const pan = ctx.createStereoPanner();
      const bus = this.buses[SOUNDS[id]?.bus ?? "bed"];
      src.connect(gain).connect(pan).connect(bus);
      src.start();
      v = { src, gain, pan, silent: true };
      this.loops.set(id, v);
    }
    const where = !at
      ? { gain: 0, pan: 0 }
      : opts?.unplaced
        ? { gain: 1, pan: 0 }
        : spatialize(at.x, at.y, this.listenX, this.listenY, this.zoomScale, this.settings.monoAudio);
    const t = ctx.currentTime;
    const tau = opts?.tau ?? 0.08;
    const targetGain = (SOUNDS[id]?.gain ?? 0.6) * (opts?.gain ?? 1) * where.gain;
    if (at && v.silent && opts?.rate !== undefined) {
      v.src.playbackRate.cancelScheduledValues(t);
      v.src.playbackRate.setValueAtTime(opts.rate, t);
    } else if (opts?.rate !== undefined) {
      v.src.playbackRate.setTargetAtTime(opts.rate, t, 0.05);
    }
    v.silent = targetGain <= 0.005;
    v.gain.gain.setTargetAtTime(targetGain, t, tau);
    v.pan.pan.setTargetAtTime(where.pan, t, tau);
  }

  /** Stops world SFX, walking loops, and active speech (match ended or left), optionally preserving named SFX such as core_destroyed. */
  stopWorld(keepAnnouncer = false, keepIds?: ReadonlySet<string>): void {
    for (const [key, p] of Array.from(this.playing.entries())) {
      if (keepIds?.has(p.id)) continue;
      this.stop(key, 0.04);
    }
    this.pool.clear();
    for (const v of this.loops.values()) {
      try {
        v.src.stop();
      } catch {
        // already stopped
      }
    }
    this.loops.clear();
    // Kept announcer means the match has ended (left: a new match starts clean): from now on only its end sounds.
    this.matchOver = keepAnnouncer;
    // At the match's end a line in progress is spoken to its end; lines still waiting are not.
    this.speech.dropWaiting(this.currentTime);
    this.announcer.dropWhere((event) => !callAfterEnd(event));
    if (!keepAnnouncer) {
      this.stopVoiceLine(0.04);
      this.stopAnnouncer();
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
    this.apply(this.settings);
  }

  music(track: MusicTrack): void {
    if (!this.ctx || !this.buses) {
      this.musicWanted = track;
      return;
    }
    this.musicPlayer.setMode(this.ctx, this.buses.music, this.buses.bed, track);
    this.apply(this.settings);
  }

  setMusicIntensity(intensity: MatchMusicIntensity): void {
    if (!this.ctx) return;
    this.musicPlayer.setIntensity(this.ctx, intensity);
  }

  stinger(id: string, breathSec = 1.35): void {
    if (id === "victory" || id === "defeat") {
      if (this.ctx && this.buses) this.musicPlayer.playEndStinger(this.ctx, this.buses.music, id, breathSec);
      return;
    }
    this.play({ id });
  }

  /** Queues a MERIDIAN announcer event (optionally after a breath delay so explosions never smear onsets). */
  announce(
    event: AnnouncerEvent,
    opts?: { lane?: "top" | "bottom" | null; coreFollowup?: "core_exposed_own" | "core_exposed_enemy" | null; delaySec?: number },
  ): void {
    const fire = (): void => {
      const now = this.currentTime;
      if (this.matchOver && !callAfterEnd(event)) return;
      if (this.announcer.enqueue(now, event, opts)) this.pumpSpeech();
    };
    const delayMs = Math.round((opts?.delaySec ?? 0) * 1000);
    if (delayMs > 10) {
      const tid = window.setTimeout(() => {
        this.annDelayTimers.delete(tid);
        fire();
      }, delayMs);
      this.annDelayTimers.add(tid);
    } else {
      fire();
    }
  }

  /** Starts the next waiting line once the speech channel is free (called each frame and whenever a line ends). */
  pumpSpeech(): void {
    const next = this.speech.next(this.currentTime, this.announcer);
    if (next?.kind === "announcer") this.playAnnouncerCall(next.call);
    else if (next) this.startVoice(next.payload.go, next.payload.buf, next.payload.at);
  }

  private annKey(file: string, voice = this.settings.announcer): string {
    const exact = `ann:${voice}/${file}`;
    if (this.bank.has(exact)) return exact;
    return `ann:stadium/${file}`;
  }

  private loadAnnouncer(file: string, voice: AnnouncerVoice): Promise<AudioBuffer | null> {
    return this.bank.load(this.annKey(file, voice));
  }

  private playAnnouncerCall(call: AnnouncerPlay): void {
    const ctx = this.ctx;
    const voice = this.settings.announcer;
    const seq = ++this.annSeq;
    const fullText = [call.text, ...call.followups.map((f) => f.text)].join(" ");
    if (!ctx || !this.buses) {
      this.subtitleListener?.("MERIDIAN", fullText, "announcer", 2.0);
      return;
    }
    const now = ctx.currentTime;
    this.speech.started(now, call.file);
    this.announcer.setChannelLocked(true);
    this.announcer.markBusy(now + 1.4);
    // Preload the primary file and every compound followup concurrently so followups start with zero fetch lag.
    const allFiles = [call.file, ...call.followups.map((f) => f.file)];
    void Promise.all(allFiles.map((f) => this.loadAnnouncer(f, voice))).then((bufs) => {
      if (seq !== this.annSeq) return;
      const primary = bufs[0];
      if (!primary || !this.ctx || !this.buses) {
        this.subtitleListener?.("MERIDIAN", fullText, "announcer", 2.0);
        this.finishAnnouncer();
        return;
      }
      this.playAnnouncerBuffer(seq, primary, call.event, call.file, call.text, call.followups, bufs.slice(1), voice);
    });
  }

  private playAnnouncerBuffer(
    seq: number,
    buf: AudioBuffer,
    event: string,
    file: string,
    text: string,
    followups: AnnouncerPlay["followups"],
    followupBufs: (AudioBuffer | null)[],
    voice: AnnouncerVoice,
  ): void {
    const ctx = this.ctx;
    if (!ctx || !this.buses || seq !== this.annSeq) return;
    const now = ctx.currentTime;
    const src = ctx.createBufferSource();
    src.buffer = buf;
    const gain = ctx.createGain();
    gain.gain.value = 1;
    src.connect(gain).connect(this.buses.announcer);
    const entry = { src, gain };
    this.annSrc = entry;
    const totalEst = buf.duration + followups.reduce((acc, f, idx) => acc + f.delay + (followupBufs[idx]?.duration ?? 1.4), 0);
    this.announcer.setChannelLocked(true);
    this.announcer.markBusy(now + totalEst + 0.22);
    this.apply(this.settings);
    this.subtitleListener?.("MERIDIAN", text, "announcer", buf.duration);
    this.announcements.push({ event, file, at: Math.round(now * 100) / 100 });
    if (this.announcements.length > 60) this.announcements.shift();
    src.start(now);
    src.onended = () => {
      if (this.annSrc === entry) this.annSrc = null;
      if (seq !== this.annSeq) return;
      if (followups.length > 0) {
        const [next, ...rest] = followups;
        const [nextBuf, ...restBufs] = followupBufs;
        this.annFollowTimer = window.setTimeout(() => {
          this.annFollowTimer = null;
          if (seq !== this.annSeq) return;
          if (nextBuf) {
            this.playAnnouncerBuffer(seq, nextBuf, next.event, next.file, next.text, rest, restBufs, voice);
          } else {
            void this.loadAnnouncer(next.file, voice).then((nbuf) => {
              if (seq !== this.annSeq) return;
              if (nbuf) this.playAnnouncerBuffer(seq, nbuf, next.event, next.file, next.text, rest, restBufs, voice);
              else this.finishAnnouncer();
            });
          }
        }, Math.round(next.delay * 1000));
      } else {
        this.finishAnnouncer();
      }
    };
  }

  private finishAnnouncer(): void {
    const now = this.currentTime;
    this.announcer.setChannelLocked(false);
    this.announcer.markBusy(now + 0.22);
    this.speech.ended(now);
    this.apply(this.settings);
    this.pumpSpeech();
  }

  private stopAnnouncer(): void {
    this.annSeq++;
    this.announcer.setChannelLocked(false);
    this.speech.ended(this.currentTime);
    for (const tid of this.annDelayTimers) window.clearTimeout(tid);
    this.annDelayTimers.clear();
    if (this.annFollowTimer !== null) {
      window.clearTimeout(this.annFollowTimer);
      this.annFollowTimer = null;
    }
    if (this.annSrc && this.ctx) {
      const old = this.annSrc;
      this.annSrc = null;
      old.gain.gain.setTargetAtTime(0, this.ctx.currentTime, 0.02);
      try {
        old.src.stop(this.ctx.currentTime + 0.06);
      } catch {
        // already stopped
      }
    }
  }

  /** Plays a short sample line of the selected announcer candidate (Sound Settings Preview button). */
  previewAnnouncer(voice: AnnouncerVoice): void {
    this.unlock();
    this.stopAnnouncer();
    this.stopVoiceLine(0.08);
    const seq = ++this.annSeq;
    void this.loadAnnouncer("gate_down_enemy", voice).then((buf) => {
      if (buf && seq === this.annSeq) {
        this.playAnnouncerBuffer(seq, buf, "preview", `${voice}/gate_down_enemy`, "Enemy Gate breached.", [], [], voice);
      }
    });
  }

  /** Plays an Operative's select/preview line through voiceBus (ducks lobby music, respects mute & volumes). */
  previewOperative(figure: string): void {
    this.unlock();
    const lineId = VoiceDirector.lineFor(figure, "select");
    if (!lineId) return;
    void this.bank.load(lineId).then((buf) => {
      if (!buf || !this.ctx || !this.buses) return;
      this.stopVoiceLine(0.08);
      const src = this.ctx.createBufferSource();
      src.buffer = buf;
      const gain = this.ctx.createGain();
      gain.gain.value = 1;
      src.connect(gain).connect(this.buses.voice);
      const entry = { src, gain, id: lineId };
      this.line = entry;
      this.apply(this.settings);
      this.subtitleListener?.(figure.toUpperCase(), VoiceDirector.textFor(lineId), "voice", buf.duration);
      src.onended = () => {
        if (this.line === entry) {
          this.line = null;
          this.apply(this.settings);
        }
      };
      src.start();
    });
  }

  private stopVoiceLine(fade: number): void {
    if (this.voiceSubTimer !== null) {
      window.clearTimeout(this.voiceSubTimer);
      this.voiceSubTimer = null;
    }
    if (!this.line) return;
    const old = this.line;
    this.line = null;
    this.speech.ended(this.currentTime);
    if (this.ctx) {
      old.gain.gain.setTargetAtTime(0, this.ctx.currentTime, fade / 3);
      try {
        old.src.stop(this.ctx.currentTime + fade);
      } catch {
        // already stopped
      }
    }
  }

  /** Measures leading silence before active speech onset (capped at 0.35 s) so subtitles sync cleanly with voice audio. */
  private speechOnsetSec(buf: AudioBuffer): number {
    if (buf.numberOfChannels <= 0 || buf.length <= 0) return 0;
    const ch = buf.getChannelData(0);
    let peak = 0;
    const step = Math.max(1, Math.floor(buf.sampleRate * 0.002));
    for (let i = 0; i < ch.length; i += step) {
      const a = Math.abs(ch[i]);
      if (a > peak) peak = a;
    }
    if (peak < 1e-4) return 0;
    const thr = peak * 0.045;
    const maxSample = Math.min(ch.length, Math.floor(buf.sampleRate * 0.35));
    for (let i = 0; i < maxSample; i += step) {
      if (Math.abs(ch[i]) >= thr) return i / buf.sampleRate;
    }
    return 0;
  }

  /** An Operative's bark: said through the speech channel (now, or after the line in progress), with subtitles. */
  say(figure: string, occasion: VoiceOccasion, priority: number, at: { x: number; y: number } | null): VoiceGo | null {
    const ctx = this.ctx;
    if (!ctx || !this.buses || (this.matchOver && !lineAfterEnd(occasion))) return null;
    const lineId = VoiceDirector.lineFor(figure, occasion);
    if (!lineId) return null;
    const buf = this.bank.get(lineId);
    if (buf === undefined) {
      void this.bank.load(lineId);
      return null;
    }
    if (buf === null) return null;
    const where = spatialize(at?.x, at?.y, this.listenX, this.listenY, this.zoomScale, this.settings.monoAudio);
    if (at && where.gain < 0.22) return null;
    const now = ctx.currentTime;
    const go = this.voices.request(now, figure, occasion, priority);
    if (!go) return null;
    this.speech.wait(go.line, priority, now + VOICE_STALE[occasion], { go, buf, at });
    this.pumpSpeech();
    return go;
  }

  private startVoice(go: VoiceGo, buf: AudioBuffer, at: { x: number; y: number } | null): void {
    const ctx = this.ctx;
    if (!ctx || !this.buses) return;
    const now = ctx.currentTime;
    const where = spatialize(at?.x, at?.y, this.listenX, this.listenY, this.zoomScale, this.settings.monoAudio);
    const src = ctx.createBufferSource();
    src.buffer = buf;
    const gain = ctx.createGain();
    gain.gain.value = at ? 0.62 + 0.38 * where.gain : 1.0;
    const pan = ctx.createStereoPanner();
    pan.pan.value = at ? where.pan * 0.5 : 0;
    src.connect(gain).connect(pan).connect(this.buses.voice);
    const entry = { src, gain, id: go.line };
    this.line = entry;
    this.speech.started(now, go.line);
    src.onended = () => {
      if (this.line === entry) {
        this.line = null;
        this.speech.ended(this.currentTime);
        this.apply(this.settings);
        this.pumpSpeech();
      }
    };
    src.start(now);
    this.apply(this.settings);
    const subDelaySec = this.speechOnsetSec(buf);
    if (subDelaySec > 0.025) {
      const dur = Math.max(0.6, buf.duration - this.speechOnsetSec(buf));
      this.voiceSubTimer = window.setTimeout(() => {
        this.voiceSubTimer = null;
        if (this.line === entry) this.subtitleListener?.(go.speaker, go.text, "voice", dur);
      }, Math.round(subDelaySec * 1000));
    } else {
      this.subtitleListener?.(go.speaker, go.text, "voice", buf.duration);
    }
    this.lines.push({ line: go.line, at: Math.round(now * 100) / 100 });
    if (this.lines.length > 60) this.lines.shift();
  }

  report(): AudioReport {
    return {
      unlocked: this.ctx !== null,
      state: this.ctx?.state ?? "none",
      preset: this.settings.mixPreset,
      announcerVoice: this.settings.announcer,
      mono: this.settings.monoAudio,
      bytes: { ...this.bank.stats.bytes },
      files: this.bank.stats.files,
      failed: this.bank.stats.failed.slice(),
      fetchMs: Math.round(this.bank.stats.fetchMs),
      played: { ...this.played },
      pool: { ...this.pool.stats },
      voice: { ...this.voices.stats },
      announcer: { ...this.announcer.stats },
      lines: this.lines.slice(),
      speech: this.speech.history.slice(),
      announcements: this.announcements.slice(),
      music: this.musicPlayer.currentMode,
      musicIntensity: this.musicPlayer.currentIntensity,
    };
  }
}
