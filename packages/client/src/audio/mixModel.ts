// Pure mix model: bus gains by preset, loudness calibration, sidechain ducking and zoom-invariant spatial panning.
import type { AudioSettings, MixPreset } from "./settingsModel.ts";

export type AudioBus = "protected" | "sfx" | "bed" | "music" | "announcer" | "voice";

export interface DuckState {
  threat: boolean;
  announcer: boolean;
  voice: boolean;
  /** Local player landed a hit or took incoming damage (brief duck on voice, music, and crowd sfx). */
  personalImpact?: boolean;
  /** Heavy hit (>=15% maxIntegrity), high-impact Program, or critical incoming hit. */
  heavyImpact?: boolean;
  /** Major Program cast/area/impact: ducks ambient basic clutter & music percussion by ~3 dB. */
  programImpact?: boolean;
  /** Local player actively channeling Uplink (ducks music so coil rise commands attention). */
  uplinkChannel?: boolean;
  /** Local player resting safely inside home base / Charging Depot (gentle calm base trim). */
  safeBase?: boolean;
  /** Local player is dead: immediately pulls back combat music until respawn. */
  dead?: boolean;
}

export interface BusGains {
  master: number;
  protected: number;
  sfx: number;
  bed: number;
  music: number;
  announcer: number;
  voice: number;
  limiterThresholdDb: number;
  limiterRatio: number;
}

interface PresetProfile {
  master: number;
  protected: number;
  sfx: number;
  bed: number;
  musicMatch: number;
  musicMenu: number;
  announcer: number;
  voice: number;
  limiterThresholdDb: number;
  limiterRatio: number;
}

/**
 * Calibrated linear multipliers so standard gameplay averages ~-24 LUFS integrated (TP <= -1.0 dBTP),
 * menu themes sit around -25 LUFS (previously -38.3 LUFS), and announcer/threats cut cleanly through fights.
 */
const PROFILES: Record<MixPreset, PresetProfile> = {
  standard: {
    master: 0.80,
    protected: 1.05,
    sfx: 0.68,
    bed: 0.52,
    musicMatch: 0.86,
    musicMenu: 1.32,
    announcer: 1.02,
    voice: 0.88,
    limiterThresholdDb: -6,
    limiterRatio: 12,
  },
  focused: {
    master: 0.80,
    protected: 1.18,
    sfx: 0.78,
    bed: 0.20,
    musicMatch: 0.46,
    musicMenu: 0.96,
    announcer: 1.10,
    voice: 0.70,
    limiterThresholdDb: -6,
    limiterRatio: 12,
  },
  broadcast: {
    master: 0.82,
    protected: 1.02,
    sfx: 0.64,
    bed: 0.44,
    musicMatch: 1.12,
    musicMenu: 1.42,
    announcer: 1.16,
    voice: 0.92,
    limiterThresholdDb: -5,
    limiterRatio: 10,
  },
  night: {
    master: 0.56,
    protected: 0.96,
    sfx: 0.62,
    bed: 0.22,
    musicMatch: 0.68,
    musicMenu: 0.95,
    announcer: 0.94,
    voice: 0.82,
    limiterThresholdDb: -16,
    limiterRatio: 16,
  },
};

export function dbToGain(db: number): number {
  return Math.pow(10, db / 20);
}

/** Per-bus linear ducking multipliers (max attenuation wins per bus; protectedBus is never ducked). */
export function duckMultipliers(active: DuckState): Record<AudioBus, number> {
  let sfxDb = 0;
  let bedDb = 0;
  let musicDb = 0;
  let voiceDb = 0;
  if (active.threat) {
    sfxDb = Math.min(sfxDb, -5.0);
    bedDb = Math.min(bedDb, -6.5);
    musicDb = Math.min(musicDb, -4.5);
  }
  if (active.announcer) {
    sfxDb = Math.min(sfxDb, -4.0);
    bedDb = Math.min(bedDb, -5.5);
    musicDb = Math.min(musicDb, -5.5);
  }
  if (active.voice) {
    // A line of an Operative has to be understood over a fight: hits step back by more than a just noticeable step.
    sfxDb = Math.min(sfxDb, -4.0);
    bedDb = Math.min(bedDb, -3.5);
    musicDb = Math.min(musicDb, -4.5);
  }
  if (active.personalImpact) {
    sfxDb = Math.min(sfxDb, -2.5);
    musicDb = Math.min(musicDb, -3.2);
    voiceDb = Math.min(voiceDb, -2.8);
  }
  if (active.heavyImpact) {
    sfxDb = Math.min(sfxDb, -4.0);
    bedDb = Math.min(bedDb, -5.0);
    musicDb = Math.min(musicDb, -5.0);
    voiceDb = Math.min(voiceDb, -4.2);
  }
  if (active.programImpact) {
    sfxDb = Math.min(sfxDb, -4.5);
    bedDb = Math.min(bedDb, -5.0);
    musicDb = Math.min(musicDb, -4.5);
  }
  if (active.uplinkChannel) {
    bedDb = Math.min(bedDb, -4.0);
    musicDb = Math.min(musicDb, -5.2);
  }
  if (active.safeBase) {
    musicDb = Math.min(musicDb, -2.0);
  }
  if (active.dead) {
    musicDb = Math.min(musicDb, -7.5);
  }
  return {
    protected: 1,
    sfx: dbToGain(sfxDb),
    bed: dbToGain(bedDb),
    music: dbToGain(musicDb),
    announcer: 1,
    voice: dbToGain(voiceDb),
  };
}

/** Ducks local incoming-damage transients cleanly underneath announcer callouts, Operative speech, and interrupt alerts (e.g. Uplink break). */
export function incomingDuckGain(active: { announcer: boolean; voice: boolean; interrupt: boolean }): number {
  let db = 0;
  if (active.interrupt) db = Math.min(db, -10.0);
  if (active.announcer) db = Math.min(db, -7.0);
  if (active.voice) db = Math.min(db, -5.0);
  return dbToGain(db);
}

/** Threat-ranked attenuation for non-player crowd hits and ambient drone waves as fight density rises (0..1). */
export function crowdTrimGains(density: number): { crowd: number; ambient: number } {
  const d = Math.max(0, Math.min(1, density));
  return {
    crowd: dbToGain(-2.5 - 3.5 * d),
    ambient: dbToGain(-4.5 - 5.0 * d),
  };
}

/** Computes target Web Audio bus gains from user settings, preset, menu/match context, and active ducking. */
export function computeBusGains(settings: AudioSettings, duck: DuckState, inMenu: boolean): BusGains {
  const p = PROFILES[settings.mixPreset] ?? PROFILES.standard;
  const d = duckMultipliers(duck);
  const master = settings.muted ? 0 : settings.masterVolume * p.master;
  const musicScale = inMenu ? p.musicMenu : p.musicMatch;
  return {
    master,
    // Protected alerts follow SFX volume with a minimum floor (0.35) when SFX > 0 so warnings stay audible.
    protected: (settings.sfxVolume > 0 ? Math.max(0.35, settings.sfxVolume) : 0) * p.protected * d.protected,
    sfx: settings.sfxVolume * p.sfx * d.sfx,
    bed: settings.sfxVolume * p.bed * d.bed,
    music: settings.musicVolume * musicScale * d.music,
    announcer: settings.announcerVolume * p.announcer * d.announcer,
    voice: settings.voiceVolume * p.voice * d.voice,
    limiterThresholdDb: p.limiterThresholdDb,
    limiterRatio: p.limiterRatio,
  };
}

/**
 * Full volume within NEAR screen-equivalent metres, silent beyond FAR. The stereo pan reaches MAX_PAN at the edge of
 * the screen (PAN_EDGE metres to the side of the camera's focus at the default zoom): what happens on the left of the
 * picture is heard on the left.
 */
export const SPATIAL_NEAR = 11;
export const SPATIAL_FAR = 32;
export const MAX_PAN = 0.85;
export const PAN_EDGE = 13.5;

export interface SpatialResult {
  gain: number;
  pan: number;
}

/**
 * Zoom-invariant top-down screen-space spatializer.
 * `zoomScale` = current camera visible span / reference span (1.0 at default zoom), keeping screen-edge
 * sounds consistent when zooming in or out. Mono mode forces pan = 0 while preserving distance rolloff.
 */
export function spatialize(
  x: number | undefined,
  y: number | undefined,
  listenX: number,
  listenY: number,
  zoomScale = 1,
  mono = false,
): SpatialResult {
  if (x === undefined || y === undefined) return { gain: 1, pan: 0 };
  const invZoom = 1 / Math.max(0.65, Math.min(1.65, zoomScale));
  const dx = (x - listenX) * invZoom;
  const dy = (y - listenY) * 1.2 * invZoom;
  const d = Math.hypot(dx, dy);
  const gain = d <= SPATIAL_NEAR ? 1 : d >= SPATIAL_FAR ? 0 : Math.pow(1 - (d - SPATIAL_NEAR) / (SPATIAL_FAR - SPATIAL_NEAR), 1.6);
  const pan = mono ? 0 : Math.max(-MAX_PAN, Math.min(MAX_PAN, (dx / PAN_EDGE) * MAX_PAN));
  return { gain, pan };
}
