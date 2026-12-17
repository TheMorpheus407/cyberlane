// Settings, DEFAULT_SETTINGS of packages/client/src/settings.ts: the part of that file that is plain logic,
// lifted out for the port by port/client/lift.ts (port/client/decisions.tsv). Generated; the browser client does not import it.
import { type AudioSettings } from "../src/audio/settingsModel.ts";
import { type QualityPreference } from "./game/render/quality.ts";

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
