// Audio settings schema, defaults, preset identifiers and URL query overrides (pure: no DOM, no Web Audio).

export type MixPreset = "standard" | "focused" | "broadcast" | "night";
export type AnnouncerVoice = "stadium" | "anchor" | "system" | "robot_arena" | "robot_system" | "robot_mascot";
export type SubtitleScale = 1 | 1.5 | 2;

export interface AudioSettings {
  masterVolume: number;
  sfxVolume: number;
  announcerVolume: number;
  voiceVolume: number;
  musicVolume: number;
  muted: boolean;
  mixPreset: MixPreset;
  announcer: AnnouncerVoice;
  monoAudio: boolean;
  subtitles: boolean;
  subtitleScale: SubtitleScale;
  visualCues: boolean;
  /** The figures speak on every occasion of their bibles; off: only their take-down line (voiceDirector.ts). */
  moreLines: boolean;
}

export const MIX_PRESETS: readonly { value: MixPreset; label: string; note: string }[] = [
  { value: "standard", label: "Standard", note: "Balanced competitive mix (-24 LUFS target)" },
  { value: "focused", label: "Focused", note: "Higher combat & alert clarity, quieter music and bed" },
  { value: "broadcast", label: "Broadcast", note: "Fuller MERIDIAN music and prominent announcer" },
  { value: "night", label: "Night / Quiet", note: "Reduced peaks and softer overall dynamics" },
];

export const ANNOUNCER_VOICES: readonly { value: AnnouncerVoice; label: string }[] = [
  { value: "robot_system", label: "Robot · System" },
  { value: "stadium", label: "Stadium · Harrison" },
  { value: "anchor", label: "Anchor · Nolan" },
  { value: "system", label: "System · Vera" },
  { value: "robot_arena", label: "Robot · Arena" },
  { value: "robot_mascot", label: "Robot · Mascot (Arcade)" },
];

export const SUBTITLE_SCALES: readonly { value: SubtitleScale; label: string }[] = [
  { value: 1, label: "100%" },
  { value: 1.5, label: "150%" },
  { value: 2, label: "200%" },
];

export const DEFAULT_AUDIO_SETTINGS: AudioSettings = {
  masterVolume: 0.85,
  sfxVolume: 0.85,
  announcerVolume: 0.95,
  voiceVolume: 0.85,
  musicVolume: 0.65,
  muted: false,
  mixPreset: "standard",
  announcer: "robot_system",
  monoAudio: false,
  subtitles: true,
  subtitleScale: 1,
  visualCues: true,
  moreLines: false,
};

export function parseMixPreset(v: unknown): MixPreset {
  return v === "standard" || v === "focused" || v === "broadcast" || v === "night" ? v : DEFAULT_AUDIO_SETTINGS.mixPreset;
}

export function parseAnnouncerVoice(v: unknown): AnnouncerVoice {
  return ANNOUNCER_VOICES.find((voice) => voice.value === v)?.value ?? DEFAULT_AUDIO_SETTINGS.announcer;
}

export function parseSubtitleScale(v: unknown): SubtitleScale {
  const n = Number(v);
  return n === 1.5 ? 1.5 : n === 2 ? 2 : 1;
}

export function clampVolume(v: unknown, fallback: number): number {
  const n = Number(v);
  return Number.isFinite(n) ? Math.max(0, Math.min(1, n)) : fallback;
}
