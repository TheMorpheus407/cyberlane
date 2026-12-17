// Adaptive Web Audio music player: smooth menu themes, bar-locked 3-stem match music, ambience & end stingers.
import type { SoundBank } from "./bank.ts";
import { MATCH_BAR_SECONDS, type MatchMusicIntensity, nextBarTime } from "./musicDirector.ts";
import { SOUNDS } from "./soundMap.ts";

export type MusicMode = "menu" | "match" | null;

/** The loops that lie under a match on the bed bus: the district's hum and the rain on its streets. */
const BEDS = ["district_bluehour_loop", "district_rain_loop"] as const;

interface StemSlot {
  src: AudioBufferSourceNode;
  gain: GainNode;
}

const STEM_ID: Record<MatchMusicIntensity, string> = {
  base: "music:match_base",
  calm: "music:match_loop",
  objective: "music:match_objective",
  core: "music:match_core",
};

export class MusicPlayer {
  private readonly bank: SoundBank<AudioBuffer>;
  private readonly musicUrls: Record<string, string>;
  private mode: MusicMode = null;
  private intensity: MatchMusicIntensity = "calm";
  private menuEl: HTMLAudioElement | null = null;
  private menuGain: GainNode | null = null;
  private menuTurn = 0;
  private stemOrigin = 0;
  private readonly stems = new Map<MatchMusicIntensity, StemSlot>();
  private stemLp: BiquadFilterNode | null = null;
  private stemBassCarve: BiquadFilterNode | null = null;
  /** The beds under a match, in the order of BEDS. */
  private ambience: StemSlot[] = [];
  private bedsLoading = false;
  private endTimer: number | null = null;
  private stingerSrc: AudioBufferSourceNode | null = null;

  constructor(bank: SoundBank<AudioBuffer>, musicUrls: Record<string, string>) {
    this.bank = bank;
    this.musicUrls = musicUrls;
  }

  get currentMode(): MusicMode {
    return this.mode;
  }

  get currentIntensity(): MatchMusicIntensity {
    return this.intensity;
  }

  setMode(ctx: AudioContext, musicBus: GainNode, bedBus: GainNode, next: MusicMode): void {
    if (next === this.mode) return;
    this.clearEndTimer();
    this.stopStinger(ctx);
    this.fadeOutCurrent(ctx, 0.35);
    this.mode = next;
    if (next === "menu") {
      this.startMenu(ctx, musicBus);
    } else if (next === "match") {
      this.intensity = "calm";
      this.startMatch(ctx, musicBus, bedBus);
    }
  }

  /** Transitions smoothly to a new match intensity: immediate on safe-base/death pullback, bar-locked on lane/Core shifts. */
  setIntensity(ctx: AudioContext, next: MatchMusicIntensity): void {
    if (this.mode !== "match" || next === this.intensity) return;
    const prev = this.intensity;
    this.intensity = next;
    // Entering safe base / death pullback must land immediately on the respawn/touchdown frame (no waiting for next bar!).
    const immediate = next === "base" || prev === "base";
    const grid = next === "core" ? MATCH_BAR_SECONDS * 0.25 : MATCH_BAR_SECONDS * 0.5;
    const at = immediate ? ctx.currentTime + 0.015 : nextBarTime(ctx.currentTime, this.stemOrigin, grid);
    const fadeSec = next === "base" ? 0.35 : prev === "base" ? 0.70 : next === "core" ? 0.45 : prev === "calm" ? 0.85 : 1.35;
    for (const [key, slot] of this.stems) {
      const target = key === next ? 1 : 0;
      const g = slot.gain.gain;
      const now = ctx.currentTime;
      const cur = g.value;
      g.cancelScheduledValues(now);
      g.setValueAtTime(cur, now);
      if (at > now) g.setValueAtTime(cur, at);
      g.linearRampToValueAtTime(target, at + fadeSec);
    }
  }

  /** Shapes active match stems for death pullback, safe-base serenity, Uplink softening, and Program/heavy carving. */
  setContext(ctx: AudioContext, opts: { uplinkChannel: boolean; safeBase: boolean; dead?: boolean; heavyCarve: boolean; programCarve?: boolean }): void {
    const t = ctx.currentTime;
    if (this.stemLp) {
      const targetHz = opts.dead ? 680 : opts.safeBase ? 2000 : opts.uplinkChannel ? 2400 : opts.programCarve ? 3600 : 18000;
      const tau = opts.dead ? 0.16 : opts.programCarve ? 0.022 : opts.safeBase || opts.uplinkChannel ? 0.20 : 0.28;
      this.stemLp.frequency.setTargetAtTime(targetHz, t, tau);
    }
    if (this.stemBassCarve) {
      const targetDb = opts.heavyCarve ? -4.8 : 0;
      this.stemBassCarve.gain.setTargetAtTime(targetDb, t, opts.heavyCarve ? 0.022 : 0.14);
    }
  }

  /** Match end choreography: fade match stems fast, keep subtle nocturnal ambience bed alive, wait `breathSec`, then play victory/defeat. */
  playEndStinger(ctx: AudioContext, musicBus: GainNode, id: "victory" | "defeat", breathSec = 1.35): void {
    this.clearEndTimer();
    this.fadeOutCurrent(ctx, 0.22, true);
    // Keep the beds comfortably audible under the end screen so it never drops into dead silence.
    this.ambience.forEach((bed, i) => {
      bed.gain.gain.cancelScheduledValues(ctx.currentTime);
      bed.gain.gain.setTargetAtTime(SOUNDS[BEDS[i]].gain * 1.45, ctx.currentTime, 0.35);
    });
    this.mode = null;
    const go = (): void => {
      this.endTimer = null;
      void this.bank.load(id).then((buf) => {
        if (!buf) return;
        this.stopStinger(ctx);
        const src = ctx.createBufferSource();
        src.buffer = buf;
        const g = ctx.createGain();
        g.gain.value = SOUNDS[id]?.gain ?? 0.95;
        src.connect(g).connect(musicBus);
        src.start();
        this.stingerSrc = src;
        src.onended = () => {
          if (this.stingerSrc === src) this.stingerSrc = null;
        };
      });
    };
    if (breathSec <= 0) go();
    else this.endTimer = window.setTimeout(go, Math.round(breathSec * 1000));
  }

  private startMenu(ctx: AudioContext, musicBus: GainNode): void {
    const id = this.menuTurn++ % 2 === 0 ? "menu_theme_a" : "menu_theme_b";
    const url = this.musicUrls[id];
    if (!url) return;
    const el = new Audio(url);
    el.preload = "auto";
    const src = ctx.createMediaElementSource(el);
    const g = ctx.createGain();
    g.gain.setValueAtTime(0.001, ctx.currentTime);
    g.gain.linearRampToValueAtTime(1, ctx.currentTime + 0.55);
    src.connect(g).connect(musicBus);
    el.addEventListener("ended", () => {
      if (this.menuEl === el && this.mode === "menu") {
        this.menuEl = null;
        this.menuGain = null;
        this.startMenu(ctx, musicBus);
      }
    });
    this.menuEl = el;
    this.menuGain = g;
    void el.play().catch(() => {
      // Autoplay blocked before first gesture; retried on unlock.
    });
  }

  private startMatch(ctx: AudioContext, musicBus: GainNode, bedBus: GainNode): void {
    const lp = ctx.createBiquadFilter();
    lp.type = "lowpass";
    lp.frequency.value = 18000;
    lp.Q.value = 0.707;
    const carve = ctx.createBiquadFilter();
    carve.type = "peaking";
    carve.frequency.value = 85;
    carve.Q.value = 1.1;
    carve.gain.value = 0;
    lp.connect(carve).connect(musicBus);
    this.stemLp = lp;
    this.stemBassCarve = carve;

    void this.bank.load(STEM_ID.calm).then((calmBuf) => {
      if (!calmBuf || this.mode !== "match" || !this.stemLp) return;
      this.stemOrigin = ctx.currentTime + 0.05;
      this.attachStem(ctx, this.stemLp, "calm", calmBuf, this.intensity === "calm" ? 1 : 0, 0);
      // Load adaptive escalation and safe-base sanctuary layers locked to the exact same bar phase.
      for (const layer of ["base", "objective", "core"] as const) {
        if (!this.bank.has(STEM_ID[layer])) continue;
        void this.bank.load(STEM_ID[layer]).then((buf) => {
          if (!buf || this.mode !== "match" || this.stems.has(layer) || !this.stemLp) return;
          const elapsed = Math.max(0, ctx.currentTime - this.stemOrigin);
          const offset = elapsed % buf.duration;
          this.attachStem(ctx, this.stemLp, layer, buf, this.intensity === layer ? 1 : 0, offset);
        });
      }
    });
    if (!this.ambience.length && !this.bedsLoading) {
      this.bedsLoading = true;
      void Promise.all(BEDS.map(id => this.bank.load(id))).then((bufs) => {
        this.bedsLoading = false;
        if ((this.mode !== "match" && !this.stingerSrc) || this.ambience.length || bufs.some(buf => !buf)) return;
        for (const [i, buf] of bufs.entries()) {
          const src = ctx.createBufferSource();
          src.buffer = buf;
          src.loop = true;
          const g = ctx.createGain();
          g.gain.setValueAtTime(0, ctx.currentTime);
          g.gain.setTargetAtTime(SOUNDS[BEDS[i]].gain, ctx.currentTime, 0.45);
          src.connect(g).connect(bedBus);
          src.start();
          this.ambience.push({ src, gain: g });
        }
      });
    }
  }

  private attachStem(
    ctx: AudioContext,
    dest: AudioNode,
    key: MatchMusicIntensity,
    buf: AudioBuffer,
    initialGain: number,
    offset: number,
  ): void {
    const src = ctx.createBufferSource();
    src.buffer = buf;
    src.loop = true;
    const g = ctx.createGain();
    const now = ctx.currentTime;
    g.gain.setValueAtTime(0, now);
    if (initialGain > 0) g.gain.setTargetAtTime(initialGain, now, 0.35);
    src.connect(g).connect(dest);
    src.start(now, offset);
    this.stems.set(key, { src, gain: g });
  }

  private fadeOutCurrent(ctx: AudioContext, fadeSec: number, keepAmbience = false): void {
    const now = ctx.currentTime;
    if (this.menuEl) {
      const el = this.menuEl;
      const g = this.menuGain;
      this.menuEl = null;
      this.menuGain = null;
      if (g) g.gain.setTargetAtTime(0, now, fadeSec / 3);
      window.setTimeout(() => el.pause(), Math.round(fadeSec * 1000));
    }
    const toStop = [...this.stems.values(), ...(keepAmbience ? [] : this.ambience)];
    for (const slot of toStop) {
      slot.gain.gain.cancelScheduledValues(now);
      slot.gain.gain.setTargetAtTime(0, now, fadeSec / 3);
      try {
        slot.src.stop(now + fadeSec + 0.05);
      } catch {
        // already stopped
      }
    }
    this.stems.clear();
    if (!keepAmbience) this.ambience = [];
    this.stemLp = null;
    this.stemBassCarve = null;
  }

  private stopStinger(ctx: AudioContext): void {
    if (!this.stingerSrc) return;
    try {
      this.stingerSrc.stop(ctx.currentTime + 0.05);
    } catch {
      // already stopped
    }
    this.stingerSrc = null;
  }

  private clearEndTimer(): void {
    if (this.endTimer !== null) {
      window.clearTimeout(this.endTimer);
      this.endTimer = null;
    }
  }
}
