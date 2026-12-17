// Player settings, kept in localStorage. Defaults are what a LoL player expects; everything here is optional.
import {
  clampVolume,
  DEFAULT_AUDIO_SETTINGS,
  parseAnnouncerVoice,
  parseMixPreset,
  parseSubtitleScale,
  type AudioSettings,
} from "./audio/settingsModel.ts";
import { qualityPreference, type QualityPreference } from "./game/render/quality.ts";

export interface Settings extends AudioSettings {
  worldQuality: QualityPreference;
  /** Move the camera when the mouse touches the screen edge. */
  edgePan: boolean;
  mouseCapture: boolean;
  /** Camera speed for edge and arrow-key panning, metres per second. */
  panSpeed: number;
  /** Camera starts locked on the own Operative. */
  cameraLocked: boolean;
  /** Mark on enemy Drone health bars: below it, one basic attack kills. */
  lastHitMarker: boolean;
  /** Floating numbers for own damage. */
  damageNumbers: boolean;
  screenShake: boolean;
  reducedMotion: boolean;
  /** Brief diagonal cut-in announcement banner on own ultimate casts (automatically simplified if reducedMotion is on). */
  ultimateCutIn: boolean;
  /** Program keys cast at the cursor at once (quick cast). Programs arrive in M3. */
  quickCast: boolean;
  /** Shift + right click is an attack-move click (the click without the attack-move key first). */
  attackMoveClick: boolean;
  /** The world as models: the map from the world kit, Node, Gate and Core, Drones and neutrals; off: the graybox. */
  world: boolean;
  /** The Operatives as their figures (GLB models with clips); off: the placeholder bodies of M2. */
  figures: boolean;
  /** Live 3D figure on shop, room and result stages; off: static stage painting (splash composition). */
  stage3d: boolean;
}

export const DEFAULT_SETTINGS: Settings = {
  worldQuality: "auto",
  edgePan: true,
  mouseCapture: true,
  panSpeed: 36,
  cameraLocked: false,
  lastHitMarker: true,
  damageNumbers: true,
  screenShake: true,
  reducedMotion: false,
  ultimateCutIn: true,
  quickCast: true,
  attackMoveClick: true,
  world: true,
  figures: true,
  stage3d: false,
  ...DEFAULT_AUDIO_SETTINGS,
};

const KEY = "cyberlane.settings.v1";

export function loadSettings(): Settings {
  try {
    const raw = localStorage.getItem(KEY);
    const parsed = raw ? (JSON.parse(raw) as Partial<Settings>) : {};
    const out = { ...DEFAULT_SETTINGS };
    for (const k of Object.keys(DEFAULT_SETTINGS) as (keyof Settings)[]) {
      if (typeof parsed[k] === typeof DEFAULT_SETTINGS[k]) (out as Record<string, unknown>)[k] = parsed[k];
    }
    // URL overrides for tests and quick checks: ?world=0&edgepan=0&preset=focused&announcer=system&mono=1
    const q = new URLSearchParams(location.search);
    out.worldQuality = qualityPreference(q.get("quality") ?? out.worldQuality);
    if (q.has("world")) out.world = q.get("world") === "1";
    if (q.has("capture")) out.mouseCapture = q.get("capture") === "1";
    if (q.has("edgepan")) out.edgePan = q.get("edgepan") === "1";
    if (q.has("figures")) out.figures = q.get("figures") === "1";
    if (q.has("stage3d")) out.stage3d = q.get("stage3d") === "1";
    if (q.get("stage") === "3d") out.stage3d = true;
    if (q.get("stage") === "art") out.stage3d = false;
    if (q.has("mute")) out.muted = q.get("mute") === "1";
    if (q.has("preset")) out.mixPreset = parseMixPreset(q.get("preset"));
    if (q.has("announcer")) out.announcer = parseAnnouncerVoice(q.get("announcer"));
    if (q.has("mono")) out.monoAudio = q.get("mono") === "1";
    if (q.has("subtitles")) out.subtitles = q.get("subtitles") === "1";
    if (q.has("subscale")) out.subtitleScale = parseSubtitleScale(q.get("subscale"));
    if (q.has("visualcues")) out.visualCues = q.get("visualcues") === "1";
    if (q.has("cutin")) out.ultimateCutIn = q.get("cutin") === "1";
    if (q.has("shake")) out.screenShake = q.get("shake") === "1";
    out.mixPreset = parseMixPreset(out.mixPreset);
    out.announcer = parseAnnouncerVoice(out.announcer);
    out.subtitleScale = parseSubtitleScale(out.subtitleScale);
    for (const k of ["masterVolume", "sfxVolume", "announcerVolume", "musicVolume", "voiceVolume"] as const) {
      out[k] = clampVolume(out[k], DEFAULT_SETTINGS[k]);
    }
    out.panSpeed = Number.isFinite(out.panSpeed) ? Math.max(12, Math.min(72, out.panSpeed)) : DEFAULT_SETTINGS.panSpeed;
    return out;
  } catch {
    return { ...DEFAULT_SETTINGS };
  }
}

export function saveSettings(s: Settings): void {
  try {
    localStorage.setItem(KEY, JSON.stringify(s));
  } catch {
    // private mode: settings last for this page only
  }
}
