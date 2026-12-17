// One match on screen: receives views, predicts the own Operative, interpolates the rest, turns input into
// orders, and draws the scene and the HUD every frame.
import * as THREE from "three";
import "./world.css";
import { CombatFeedback, type CombatBody } from "./combatFeedback.ts";
import { Vfx } from "./vfx.ts";
import type { Command, EntityView, MatchStart, PlayerView, ServerMessage, StructureView, TeamName, ViewEvent, ViewMessage } from "@cyberlane/protocol";
import { effectTick, ViewDecoder } from "@cyberlane/protocol";
import type { Preview } from "@cyberlane/sim";
import { createPreview } from "@cyberlane/sim";
import type { Action, KeyMap } from "../keybindings.ts";
import type { ProgramInfo } from "../programs/model.ts";
import { ProgramBook } from "../programs/model.ts";
import { ProgramVisuals } from "../programs/visuals.ts";
import { Shop } from "../shop/shop.ts";
import type { AutoBuy } from "../presets/autoBuy.ts";
import { startAutoBuy } from "../presets/matchAutoBuy.ts";
import type { SlotLock, SlotStatus } from "./actionbar.ts";
import { ActionBar } from "./actionbar.ts";
import type { ActionKind } from "./actionGate.ts";
import { ActionGate } from "./actionGate.ts";
import { followAttackMove, OrderGate } from "./orderGate.ts";
import { ConcealDisplay } from "./concealModel.ts";
import { ProgramLaunch, type ProgramBolt } from "./programLaunch.ts";
import { ShotContacts } from "./vfxShotContacts.ts";
import { AttackPredictor, type PredictedShot } from "./attackPredict.ts";
import type { DrawnUnit } from "./castPredict.ts";
import { CastPredictor } from "./castPredict.ts";
import type { QueuedCast } from "./castQueue.ts";
import { CastQueue } from "./castQueue.ts";
import type { AimResult, AimUnit } from "./castAim.ts";
import { aimCast, CAST_REASON_TEXT, readiness } from "./castAim.ts";
import { Holograms, type HoloLook, type HoloShape } from "./holograms.ts";
import { ProgramFx } from "./programFx.ts";
import { DeathRecap } from "./recap.ts";
import { StatusMarks } from "./statusMarks.ts";
import type { Net } from "../net.ts";
import type { Settings } from "../settings.ts";
import { CAMERA, CameraRig } from "./camera.ts";
import { BACKGROUND, MARKER_ATTACK, TEAM_COLOR, TOWER_RANGE } from "./colors.ts";
import { Effects } from "./effects.ts";
import { groundRingDepth } from "./structureModels.ts";
import { droneLastHitReward } from "./vfxLastHitModel.ts";
import { FogField } from "./fog.ts";
import { chargeWaitModel } from "./guide/chargeWaitModel.ts";
import { emptySlotMessage } from "./guide/emptySlotModel.ts";
import { FirstCastGuide } from "./guide/firstCastGuide.ts";
import { firstCastGuideModel } from "./guide/firstCastGuideModel.ts";
import { FirstProgramGuide } from "./guide/firstProgramGuide.ts";
import { firstProgramGuideState, type FirstProgramGuideState } from "./guide/firstProgramGuideModel.ts";
import { ContactViews } from "./contactViews.ts";
import { attachedPlate, clampUnitPlate, PlateSmoother, separateCombatPlates, type CombatPlate } from "./plateLayout.ts";
import { directStrike, dashTravel, interruptingContact, pendingDamage, waitForDashContact } from "./dashContact.ts";
import type { ScreenBounds } from "./hud/transientLayoutModel.ts";
import { contactIntegrity, meterLoss } from "./contactIntegrity.ts";
import { firstCastProgress, moveGuideProgress } from "./guide/guideProgress.ts";
import { LaneGuide } from "./guide/laneGuide.ts";
import { LaneGuideModel } from "./guide/laneGuideModel.ts";
import { MoveGuide } from "./guide/moveGuide.ts";
import { MoveGuideModel, moveGuideAnchor } from "./guide/moveGuideModel.ts";
import { Hud } from "./hud.ts";
import { creditSources } from "./hud/creditFeedbackModel.ts";
import { settingsMenu } from "./hud/settingsMenu.ts";
import { Input } from "./input.ts";
import { watchViewport } from "./viewport.ts";
import { updateShownMatrices } from "./shownMatrices.ts";
import { buildMapView } from "./mapmesh.ts";
import { foregroundBank } from "./world/foregroundBank.ts";
import type { MapView } from "./mapmesh.ts";
import { Minimap } from "./minimap.ts";
import { Nav } from "./nav.ts";
import type { TargetInfo } from "./predict.ts";
import { Predictor } from "./predict.ts";
import type { EntityState } from "./timeline.ts";
import { interpolate, Timeline } from "./timeline.ts";
import type { UnitDrawInfo } from "./units.ts";
import { BarLayer } from "./bars.ts";
import { StructureLayer, UnitLayer } from "./units.ts";
import type { Announcement, ObjectiveRules, WorldState } from "./objectives.ts";
import { announcementsOf, CampMemory, minimapMarks, objectiveRules, worldStateFromView } from "./objectives.ts";
import { ObjectiveLayer } from "./objectiveLayer.ts";
import { relayArea } from "./fog.ts";
import { UnitModelLayer } from "./unitModels.ts";
import type { WorldLibrary } from "./worldLibrary.ts";
import { neededFor } from "./worldLibrary.ts";
import { paintMapPreview } from "./loading/mapPreview.ts";
import type { LoadTarget } from "./loading/matchLoader.ts";
import { WarmStand } from "./loading/warmStand.ts";
import { worldQuality, type WorldQuality } from "./render/quality.ts";
import { FrameMeter } from "./render/rendererInfo.ts";
import { rememberFrameFigure, rendererName } from "./render/rendererProbe.ts";
import { reflectStructure } from "./world/structureLight.ts";
import { StreetBloom } from "./render/streetBloom.ts";
import { beginCombatLights, endCombatLights, pushCombatLight } from "./render/combatLights.ts";
import { HeroDepthPass } from "./render/heroDepthPass.ts";
import { matchHeroDepthRim } from "./figures.ts";
import { CoreOcclusion } from "./vfxCoreOcclusion.ts";
import { StreetOptics } from "./render/streetOptics.ts";
import { ActorRim } from "./render/actorRim.ts";
import { beginSkeletonFrame, endSkeletonFrame } from "./render/skeletonFrameCache.ts";
import { compileWithTarget } from "./render/shaderPrecompile.ts";
import type { Aabb } from "./render/occlusionCull.ts";
import { beginPresence, endPresence, pushPresence } from "./render/groundPresence.ts";
import { RING_ELEVATION } from "./world/sceneryCutaway.ts";
import { RING_RADIUS, teamRingMaterial } from "./world/teamRing.ts";
import { sampleField } from "./world/fields.ts";
import { setWorldLight, worldLight } from "./worldLight.ts";
import { MAX_HOLES, worldUniforms } from "./worldShaders.ts";
import type { WorldView } from "./worldView.ts";
import { buildWorldView } from "./worldView.ts";
import { openingKit } from "./vfxOpeningKit.ts";
import { glbStats, setWorldAnisotropy } from "./glb.ts";
import { setMaterialLayer } from "./world/materialLayer.ts";
import { setCelShadows } from "./render/celShadow.ts";
import type { FigureInstance, FigureLibrary } from "./figures.ts";
import { LOD_NEAR_DISTANCE } from "./figures.ts";
import type { AttackClip, CastClip, FigureState } from "./figureAnim.ts";
import { castClipFor } from "./figureAnim.ts";
import { castKindOf, figureFxOf } from "./figureFx/catalog.ts";
import { FigureFxPlanner } from "./figureFx/planner.ts";
import { FigureFxRenderer, type FigureFxRenderHost } from "./figureFx/renderer.ts";
import { UplinkFxRenderer } from "./figureFx/uplinkRenderer.ts";
import type { ActiveTrail, CastKind } from "./figureFx/types.ts";
import { SudoUltimateCutIn } from "./sudoFx/cutIn.ts";
import type { CutInLook } from "./sudoFx/cutIn.ts";
import type { BoneWorld } from "./heroFx/heroKit.ts";
import { heroFxKitOf, heroKitReplaces } from "./heroFx/registry.ts";
import { SudoFxManager } from "./sudoFx/sudoFxManager.ts";
import {
  basicAttackTravelTicks,
  sudoPrepRenderTick,
  sudoTargetRenderTick,
} from "./sudoAttackSync.ts";
import { basicAttackSyncFor, hidesMeleeBolt, prepTrailFor } from "./basicAttackSync.ts";
import {
  OMA_RELEASE_EPS,
  omaCastTargetRenderTick,
  omaDashLaunchRenderTick,
  omaIsRenderSyncedCast,
} from "./omaTimingSync.ts";
import { detectOwnRelocation, type OwnMotionSample } from "./cameraFocus.ts";
import { channelDurationSeconds, channelLook, uplinkChoice } from "./uplink.ts";
import { UplinkTracker, type ActiveUplinkChannel, type UplinkUnitSample } from "./uplinkState.ts";
import { outlineUniforms } from "./toon.ts";
import type { AudioEngine } from "../audio/engine.ts";
import { MatchAudioBridge } from "../audio/matchBridge.ts";
import { stillFighting } from "../audio/matchEnd.ts";
import type { MatchScripts } from "../scripts/session.ts";
import type { OverlayBody } from "../scripts/overlayModel.ts";
import { ScriptOverlayView } from "./scriptOverlayView.ts";

export interface GameOptions {
  root: HTMLElement;
  net: Net;
  match: MatchStart;
  settings: Settings;
  keys: KeyMap;
  onLeave(): void;
  /** The world's models (null: the graybox throughout). */
  world?: WorldLibrary | null;
  /** The Operative figures (null: placeholder bodies). */
  figures?: FigureLibrary | null;
  /** Sound (null: silent). */
  audio?: AudioEngine | null;
  /** The script side of this match (src/scripts/session.ts): the locked package's runtime and its panel. */
  scripts?: MatchScripts | null;
}

/** Something that can be clicked on: a unit in the view or a structure. */
interface Pickable {
  id: number;
  x: number;
  y: number;
  radius: number;
  height: number;
  team: TeamName | "N";
  kind: string;
  /** May be attacked right now (alive, vulnerable, not a placeholder). */
  attackable: boolean;
}

interface ScheduledEvent {
  tick: number;
  ev: ViewEvent;
  dashDeadline?: number;
  interruptContact?: { tick: number };
  tracer?: { start: number; origin?: { x: number; y: number; h: number } };
  /** Paid Drone rewards can already be visible beside the balance by the time the hit is drawn. */
  droneRewardShown?: boolean;
  creditAt?: number | { x: number; y: number } | null;
  /** An own attack that a predicted shot already showed. */
  predicted?: boolean;
  /** An own cast: the command it answers (for the release-to-drawn measurement). */
  sent?: SentCast;
  /** An own cast that a prediction already shows: its wind-up is not drawn a second time. */
  predictedCast?: boolean;
}

/** An action that waits for the window of an earlier own cast to close (actionGate.ts). */
interface HeldAction {
  n: number;
  cmd: Command;
}


const REJECT_TEXT: Record<string, string> = {
  notVisible: "Target not visible",
  unreachable: "Cannot get there",
  invulnerable: "Target is invulnerable",
  friendly: "Cannot attack allies",
  ownDroneNeedsAllowOwn: "Own Drones only with attack-move",
  notImplemented: "Not in play yet",
  notInBase: "Shop only in base or while offline",
  insufficientCredits: "Not enough Credits",
  dead: "Offline",
  self: "Cannot attack yourself",
};

const HEIGHT: Record<string, number> = { operative: 1.8, melee: 0.75, ranged: 0.95, siege: 1.2, outer: 5.2, middle: 5.8, gate: 5.6, core: 6, neutral: 1.2, sensor: 1.75, wrecker: 3.6 };

/** The Relay's mast where the team does not see it: drawn from the public objective state (owner, place). */
const RELAY_STANDIN: EntityView = {
  id: 0,
  kind: "neutral",
  subtype: "relay",
  team: "N",
  x: 0,
  y: 0,
  radius: 1.5,
  integrity: 1,
  maxIntegrity: 1,
  seat: -1,
  lane: null,
  targetId: null,
  sourceId: null,
  inert: true,
  shield: 0,
  moveSpeed: 0,
  effects: [],
  disabled: false,
  rooted: false,
  casting: null,
  vx: 0,
  vy: 0,
  rangeLeft: 0,
  program: null,
  vision: 0,
  hidden: false,
  buffs: [],
  expiresIn: 0,
  detects: false,
  attackCharge: 0,
};

export interface GameStats {
  frames: number;
  fps: number;
  frameMsMax: number;
  /** Input event to the end of the frame that first drew its feedback (marker, predicted movement), in ms. */
  inputToFrame: number[];
  /** Command sent to its acknowledgement, in ms. */
  ackMs: number[];
  /** Move click to the first view in which the server's position of the own Operative changed, in ms. */
  inputToServerMove: number[];
  /** Program key pressed to the end of the frame that shows its preview, in ms. */
  castKeyToPreview: number[];
  /** Release (or click) to the end of the frame that shows the cast's confirmation, in ms. */
  castReleaseToConfirm: number[];
  /** Release to the arrival of the view that holds the server's cast event, in ms. */
  castReleaseToServer: number[];
  /** Release to the frame in which the server's cast is drawn (render time reached it), in ms. */
  castReleaseToDrawn: number[];
  /**
   * Release to the end of the first frame that shows something the cast does in the world: its wind-up at the
   * Operative, or the shot, zone, telegraph or trap it creates (predicted or the server's, whichever comes first).
   */
  castReleaseToEffect: number[];
  /** Release to the end of the first frame that shows the shot, zone, telegraph or trap of the cast (not the wind-up). */
  castReleaseToObject: number[];
  /** Right click on an enemy to the end of the frame that shows the predicted shot, in ms (when in range and ready). */
  attackClickToShot: number[];
  /** Right click on an enemy to the frame that draws the server's attack (render time), in ms. */
  attackClickToServerShot: number[];
}

interface Aiming {
  slot: number;
  info: ProgramInfo;
  /** Event time of the key press, for the key-to-preview measurement until the first frame drew it. */
  pressedAt: number | null;
}

interface SentCast {
  n: number;
  slot: number;
  program: string;
  at: number;
  seq: number | null;
  /** The view with the server's cast event arrived / the render time reached it. */
  seen: boolean;
  drawn: boolean;
  /** A frame showed something the cast does / the object it creates (for the release-to-effect measurements). */
  effect: boolean;
  object: boolean;
  /** The queued cast it came from: refused as out of range, it is queued again (twice at most). */
  queued?: QueuedCast;
}

/** Predicted own basic shots are told apart from projectile entities by ids above every entity id. */
const OWN_SHOT_ID = 1_000_000_000;

export class Game implements LoadTarget {
  readonly stats: GameStats = {
    frames: 0,
    fps: 0,
    frameMsMax: 0,
    inputToFrame: [],
    ackMs: [],
    inputToServerMove: [],
    castKeyToPreview: [],
    castReleaseToConfirm: [],
    castReleaseToServer: [],
    castReleaseToDrawn: [],
    castReleaseToEffect: [],
    castReleaseToObject: [],
    attackClickToShot: [],
    attackClickToServerShot: [],
  };
  readonly match: MatchStart;
  /** Sums for the smoke run: frames, time in the unit layer (figure poses), in render(), in the whole frame (ms). */
  private worldScale = 0;
  readonly vfx: Vfx;
  readonly perf = { frames: 0, syncMs: 0, renderMs: 0, frameMs: 0, gpuMs: 0, gpuFrames: 0, calls: 0, triangles: 0 };
  /** GPU time of the render call (EXT_disjoint_timer_query_webgl2), switched on by the smoke run. */
  private gpuTimer: { ext: { TIME_ELAPSED_EXT: number }; free: WebGLQuery[]; open: WebGLQuery[] } | null = null;
  private readonly root: HTMLElement;
  private readonly net: Net;
  private readonly settings: Settings;
  private readonly keys: KeyMap;
  private readonly opts: GameOptions;
  private readonly canvas: HTMLCanvasElement;
  private laneGuide?: { model: LaneGuideModel; view: LaneGuide };
  private readonly firstProgramGuide?: { state: FirstProgramGuideState; view: FirstProgramGuide };
  private readonly firstCastGuide?: FirstCastGuide;
  private firstCastDone = firstCastProgress.completed();
  private moveGuide: { model: MoveGuideModel; view: MoveGuide } | null;
  private readonly overlay: HTMLDivElement;
  private readonly worldDetail: WorldQuality;
  private readonly frameMeter = new FrameMeter();
  private readonly bloom: StreetBloom | null;
  private readonly heroDepth: HeroDepthPass | null;
  private readonly coreOcclusion = new CoreOcclusion();
  private readonly streetOptics: StreetOptics | null;
  private readonly actorRim: ActorRim | null;
  private readonly renderer: THREE.WebGLRenderer;
  private readonly scene = new THREE.Scene();
  private readonly rig: CameraRig;
  private readonly nav: Nav;
  private readonly fog: FogField;
  private readonly mapView: MapView;
  private readonly units: UnitLayer;
  private readonly structures: StructureLayer;
  private readonly bars: BarLayer;
  private readonly effects: Effects;
  private readonly combat: CombatFeedback;
  private readonly hud: Hud;
  private readonly minimap: Minimap;
  private readonly timeline: Timeline;
  private readonly programLaunch = new ProgramLaunch();
  private readonly releases: Extract<ViewEvent, { type: "attack" }>[] = [];
  private readonly shotContacts = new ShotContacts();
  private readonly predictor: Predictor;
  private readonly decoder = new ViewDecoder();
  private readonly input: Input;
  private readonly stopWatchingViewport: () => void;
  private readonly hoverRing: THREE.Mesh;
  private readonly names = new Map<number, HTMLDivElement>();
  private readonly plateOffsets = new Map<number, CombatPlate>();
  private readonly plateSmoother = new PlateSmoother();
  private plateBounds: ScreenBounds[] = [];
  private latest: PlayerView | null = null;
  private queue: ScheduledEvent[] = [];
  private readonly contactViews = new ContactViews<PlayerView>();
  private lastPos = new Map<number, CombatBody>();
  private hidden = new Set<number>();
  private hovered: Pickable | null = null;
  private aMode = false;
  private rightDrag: { lastX: number; lastY: number; at: number } | null = null;
  private locked: boolean;
  private raf = 0;
  private lastFrame = 0;
  private fpsWindow: number[] = [];
  private lastMinimap = 0;
  private sentAt = new Map<number, number>();
  private pendingMoveProbe: { t0: number; x: number; y: number; n: number } | null = null;
  private pendingFrameInput: number | null = null;
  private fogFirst = true;
  private disposed = false;
  private menu: HTMLElement | null = null;
  private pickFrame: { view: PlayerView; states: EntityState[] } | null = null;
  // ---- Programs (M2/M3 merge)
  private readonly preview: Preview;
  private readonly book: ProgramBook;
  private readonly visuals: ProgramVisuals;
  private readonly holo: Holograms;
  private readonly marks: StatusMarks;
  private readonly scriptOverlay: ScriptOverlayView;
  private readonly fx: ProgramFx;
  private readonly bar: ActionBar;
  private readonly shop: Shop;
  private readonly autoBuy: AutoBuy | null;
  private readonly attackPred: AttackPredictor;
  private readonly castPred: CastPredictor;
  private readonly gate: ActionGate;
  /** Holds back what follows the server's order until the views show the latest own order (orderGate.ts). */
  private readonly orders = new OrderGate();
  /** The own figure's concealment as shown: the core's flag, flipped at once by an own attack or cast (concealModel.ts). */
  private readonly conceal = new ConcealDisplay();
  /** Ticks the core keeps an Operative visible after it attacks or casts (`operative.revealAfterActSeconds`). */
  private readonly revealTicks: number;
  /** Actions held back by the gate: a cast goes first, an attack after it. */
  private heldCast: HeldAction | null = null;
  private heldAttack: HeldAction | null = null;
  /** Action commands by number (an attack the core dropped for a cast in the same window is sent again). */
  private readonly actionCmds = new Map<number, Command>();
  /** The queued cast (a targeted Program walking into range), and a counter of the player's own orders. */
  private readonly castQueue = new CastQueue();
  private orderStamp = 0;
  /** Handles of units whose death the views reported (a queued cast says "target gone" for them). */
  private readonly deadUnits = new Set<number>();
  /** Interpolated units of the last frame, by handle (direction of travel for the queued cast). */
  private statesNow = new Map<number, EntityState>();
  /** Recast stage the client counts with right after a cast, until the views show it (Program id -> stage). */
  private readonly predictedStage = new Map<string, { stage: number; until: number; windowEnd: number; total: number; validUntil: number }>();
  private readonly recap: DeathRecap;
  // ---- Scripts: commands that do not come from the hand
  private readonly scripts: MatchScripts | null;
  /**
   * Who gives the command that is being sent right now: the hand (the default), the script, or the client giving
   * the hand's own earlier order again after a script's shot. Only the hand's commands count as manual.
   */
  private origin: "hand" | "script" | "resume" = "hand";
  /** Numbers of commands that did not come from the hand: their refusals are not toasts for the player. */
  private readonly foreign = new Set<number>();
  private aiming: Aiming | null = null;
  /** The aim of the last preview frame (the smoke run reads it). */
  lastAim: AimResult | null = null;
  private readonly sentCasts: SentCast[] = [];
  /** Charges spent by casts the server has not answered yet, per Program id (shown at once on the bar). */
  private readonly spent = new Map<string, { charges: number; until: number }>();
  private pendingConfirm: number | null = null;
  private pendingPreview: number | null = null;
  private attackRelease: {
    flight: PredictedShot;
    melee: boolean;
    autoRepeat: boolean;
    travelTicks: number;
    targetRenderTick: number;
    serverReadyTick: number | null;
  } | null = null;
  private attackPrepTrail: ActiveTrail | null = null;
  private attackServerReadyTick: number | null = null;
  private omaLastShield = 0;
  private omaCasts: {
    n: number;
    program: string;
    clip: CastClip | "dash";
    castKind: CastKind;
    isDirectStrike: boolean;
    isDash: boolean;
    useEst: boolean;
    shapes: { shape: HoloShape; main: boolean }[];
    color: number;
    look: HoloLook;
    ax: number;
    ay: number;
    startX: number;
    startY: number;
    targetId: number | null;
    sentEstTick: number;
    appliesTick: number | null;
    damageTick: number | null;
    windupTicks: number;
    targetTick: number;
  }[] = [];
  private pendingShotClick: number | null = null;
  private pendingShotFrame: number | null = null;
  private attackClick: { at: number; target: number; n: number } | null = null;
  /** Handles of own shots and zones already drawn once, and casts whose first effect this frame drew. */
  private readonly ownObjects = new Set<number>();
  private readonly pendingEffect: SentCast[] = [];
  private readonly pendingObject: SentCast[] = [];
  private readonly seqOfN = new Map<number, number>();
  private readonly nOfSeq = new Map<number, number>();
  private shiftHeld = false;
  private killer: string | null = null;
  /** Damage the own Programs dealt, as the server reported it (the smoke run checks hits with it). */
  private readonly programHits: { program: string; amount: number; tick: number }[] = [];
  // ---- Figures and sound (M6)
  private readonly audio: AudioEngine | null;
  private readonly matchAudio: MatchAudioBridge | null;
  private readonly figures: FigureLibrary | null;
  private readonly figureFx = new FigureFxPlanner();
  private readonly figureFxRenderer: FigureFxRenderer;
  private readonly uplinkTracker = new UplinkTracker();
  private readonly uplinkFxRenderer: UplinkFxRenderer;
  private readonly sudoFx: SudoFxManager;
  private readonly sudoCutIn: SudoUltimateCutIn;
  private readonly sudoUltimatePrograms = new Set<string>();
  /** The own figure's kit draws the exact outline of its casts: the build's telegraphs show a plain outline under it. */
  private ownTelegraphPlain = false;
  private readonly plainTelegraph: { color: number; look: "none"; opacity: number } = { color: 0, look: "none", opacity: 0 };
  private readonly kitBoneWorld: BoneWorld = (unitId, bone, out) => this.units.boneWorld(unitId, bone, out);
  /** Like `kitBoneWorld`, but false for a bone the skeleton does not have (no fallback to the hand). */
  private readonly skeletonBoneWorld: BoneWorld = (unitId, bone, out) => {
    const figure = this.units.figureOf(unitId);
    return figure?.bone(bone) ? figure.muzzleWorld(bone, null, out) : false;
  };
  private readonly uplinkSamples: UplinkUnitSample[] = [];
  private readonly uplinkByUnit = new Map<number, ActiveUplinkChannel>();
  private lastOwnServer: OwnMotionSample | null = null;
  private ownUplinkBroken = false;
  private ownUplinkCutTick = -Infinity;
  private readonly fxHost: FigureFxRenderHost;
  private readonly fxTmp = new THREE.Vector3();
  private readonly fxSec = new THREE.Vector3();
  private readonly frustum = new THREE.Frustum();
  private readonly projScreen = new THREE.Matrix4();
  private readonly viewSphere = new THREE.Sphere();
  private readonly holeP = new THREE.Vector3();
  private readonly holeQ = new THREE.Vector3();
  private readonly holeColor = new THREE.Color();
  private readonly holeViewProj = new THREE.Matrix4();
  private readonly dynOccluders: Aabb[] = [];
  private readonly namesSeen = new Set<number>();
  private readonly nameCutouts: string[] = [];
  private readonly nameStyles = new WeakMap<HTMLElement, { display: string; zIndex: string; mask: string; transform: string }>();
  private wasAlive: boolean | null = null;
  // ---- The world (kit map, structure models, Drone and neutral models, objectives)
  private readonly world: WorldLibrary | null;
  private readonly unitModels: UnitModelLayer;
  private readonly objectiveLayer: ObjectiveLayer;
  private readonly campMemory = new CampMemory();
  /** The objectives' published numbers in ticks (balance of this match). */
  private readonly objRules: ObjectiveRules;
  /** Objective announcements made in this match (smoke report), newest last. */
  readonly announced: { tick: number; text: string; team: TeamName | null }[] = [];
  private kitView: WorldView | null = null;
  private worldDirty = true;
  private worldSettled = false;
  private renderTick = 0;
  private lastWorldState: WorldState | null = null;
  /** The graybox of M2 instead of the world (smoke run's before/after; the figures stay). */
  private graybox = false;
  private readonly outlinesOn: boolean;
  // ---- The start (loading/): nothing is drawn before the world has arrived; the controls and the script wait for the clock.
  private drawing = false;
  private live = false;
  private goAt = Infinity;
  private heldView: PlayerView | null = null;
  private stand: WarmStand | null = null;
  warmFrames = 0;
  readonly soundsLoaded: Promise<void>;
  /** Smoke run only: a point the camera glides to, and a row of figures that are not seats. */
  private debugFocus: { x: number; y: number } | null = null;
  private readonly showcase: { group: THREE.Group; figure: FigureInstance | null; phase: number; cycle: boolean; yaw: number }[] = [];

  constructor(opts: GameOptions) {
    this.opts = opts;
    this.root = opts.root;
    this.net = opts.net;
    this.match = opts.match;
    this.settings = opts.settings;
    this.keys = opts.keys;
    this.locked = opts.settings.cameraLocked;
    const m = opts.match;

    this.canvas = document.createElement("canvas");
    this.canvas.className = "game-canvas";
    this.root.appendChild(this.canvas);
    // The one piece of finishing over the picture: the corners a little darker, nothing blurred (world.css).
    const vignette = document.createElement("div");
    vignette.className = "game-vignette";
    this.root.appendChild(vignette);
    this.overlay = document.createElement("div");
    this.overlay.className = "game-overlay";
    this.root.appendChild(this.overlay);
    const hudRoot = document.createElement("div");
    this.root.appendChild(hudRoot);

    // A CPU rasteriser (SwiftShader, llvmpipe) shades every pixel on the processor: there the frame is drawn without
    // multisampling and at three quarters of the resolution (the HUD is HTML and stays sharp).
    this.worldDetail = worldQuality(this.settings.worldQuality, rendererName());
    setWorldAnisotropy(this.worldDetail === "low" ? 1 : this.worldDetail === "medium" ? 4 : 16);
    const low = this.worldDetail === "low";
    this.renderer = new THREE.WebGLRenderer({ canvas: this.canvas, antialias: !low, stencil: true, powerPreference: "high-performance" });
    const q = new URLSearchParams(location.search);
    const hdrCapable = this.renderer.capabilities.isWebGL2
      && (this.renderer.extensions.has("EXT_color_buffer_float") || this.renderer.extensions.has("EXT_color_buffer_half_float"));
    const opticsOff = q.get("noOptics") === "1";
    const bloomOff = q.get("noBloom") === "1";
    const gradeOff = q.get("noGrade") === "1";
    this.streetOptics = !low && !opticsOff ? new StreetOptics(this.worldDetail, hdrCapable) : null;
    this.actorRim = low || !hdrCapable ? null : new ActorRim();
    this.bloom = !low && !(bloomOff && gradeOff)
      ? new StreetBloom({ quality: this.worldDetail, hdr: hdrCapable, bloom: !bloomOff, grade: !gradeOff })
      : null;
    this.heroDepth = this.worldDetail === "high" && this.renderer.capabilities.isWebGL2 ? new HeroDepthPass(0.75) : null;
    if (!this.heroDepth) matchHeroDepthRim.hasDepthRim.value = 0.0;
    this.renderer.info.autoReset = false;
    this.renderer.setClearColor(BACKGROUND);
    this.scene.matrixAutoUpdate = false;
    this.scene.matrixWorldAutoUpdate = false;
    this.scene.background = new THREE.Color(BACKGROUND);
    const sky = new THREE.HemisphereLight(0x9fb4ff, 0x1a1c24, 1.6);
    const sun = new THREE.DirectionalLight(0xffffff, 1.4);
    sun.position.set(-30, 60, 40);
    this.scene.add(sky, sun);
    // Every pass sees the same two lights, so three keeps the programs of the lit world models instead of looking
    // each one up again every frame; the road's mirror, which never lit them, draws with them dark.
    for (const light of [sky, sun]) light.layers.enableAll();
    this.streetOptics?.darkInMirror([sky, sun]);

    this.rig = new CameraRig(1, m.map.width, m.map.height);
    this.nav = new Nav(m.map, m.balance, m.team);
    if (m.map.id === "backstreet") this.laneGuide = { model: new LaneGuideModel(m.map, m.team, this.nav), view: new LaneGuide(this.overlay) };
    const relayRules = m.balance.objectives.relay;
    this.fog = new FogField(this.nav, m.map.width, m.map.height, relayArea(m.map, relayRules?.visionTags, relayRules?.implemented !== false));
    this.objRules = objectiveRules(m.balance);
    this.mapView = buildMapView(m.map, this.fog);
    this.scene.add(this.mapView.group);
    // Every world material reads the same fog texture and light.
    worldUniforms.fogMap.value = this.mapView.fogTexture;
    worldUniforms.mapSize.value.set(m.map.width, m.map.height);
    setWorldLight();
    this.figures = opts.figures ?? null;
    // A CPU rasteriser (SwiftShader, llvmpipe) skins every figure twice: there the ink outline pass is left out.
    this.outlinesOn = !low;
    if (this.figures) this.figures.outlines = this.outlinesOn;
    this.world = opts.world ?? null;
    if (this.world) {
      this.world.onReady = () => {
        this.worldDirty = true;
      };
      void this.world.request(m.map);
    }
    this.unitModels = new UnitModelLayer(this.scene, this.outlinesOn);
    this.audio = opts.audio ?? null;
    const figures = this.figures;
    const world = this.world;
    this.units = new UnitLayer(
      this.scene,
      m.balance,
      world
        ? {
            layer: this.unitModels,
            template: (name) => world.unit(name),
            period: (e) => this.unitPeriod(e),
            muzzle: (id) => this.structures.muzzleOf(id),
          }
        : null,
      figures
        ? {
            lib: figures,
            figureOf: (seat) => m.roster[seat]?.figure ?? null,
            state: (e, speed) => this.figureState(e, speed),
          }
        : null,
    );
    // Only the figures of this match's seats are fetched, each once; the match does not wait for them.
    if (figures) for (const id of new Set(m.roster.map((r) => r.figure))) void figures.request(id);
    this.structures = new StructureLayer(
      this.scene,
      m.map,
      m.balance,
      world
        ? {
            template: (name) => world.structure(name),
            fracture: (x, y) => {
              this.vfx.fracture(x, y);
              this.audio?.play({ id: "structure_hit", x, y });
            },
            pos: (id) => this.lastPos.get(id) ?? null,
            tick: () => this.renderTick,
            tickRate: m.tickRate,
            outlines: this.outlinesOn,
            lowDetail: !this.outlinesOn,
            inView: (x, y, r) => {
              this.viewSphere.center.set(x, r * 0.8, y);
              this.viewSphere.radius = r * 1.2;
              return this.frustum.intersectsSphere(this.viewSphere);
            },
          }
        : null,
    );
    this.objectiveLayer = new ObjectiveLayer(this.scene, (buff) => world?.kitTemplate(`pickup_${buff.toLowerCase()}`) ?? null, this.overlay);
    this.bars = new BarLayer();
    this.vfx = new Vfx(this.scene);
    this.combat = new CombatFeedback(this.overlay, this.settings, this.units, this.vfx);
    this.figureFxRenderer = new FigureFxRenderer(this.scene);
    this.uplinkFxRenderer = new UplinkFxRenderer(this.scene);
    this.sudoFx = new SudoFxManager(this.scene, m.roster.map((r) => r.figure), this.skeletonBoneWorld);
    const cutIns = new Map<string, CutInLook>();
    for (const r of m.roster) {
      const look = heroFxKitOf(r.figure)?.cutIn;
      if (look) cutIns.set(r.figure, look);
    }
    this.sudoCutIn = new SudoUltimateCutIn(this.overlay, cutIns);
    this.units.isHitStopped = (id, time) => this.sudoFx.inHitStop(id, time);
    this.units.bodyOffset = (id, time, out) => this.sudoFx.motion.sample(id, time, out);
    this.sudoFx.onKick = (unitId, dirX, dirZ, strengthPx, durationMs) => {
      if (unitId === this.latest?.self.id && this.settings.screenShake && !this.combat.reduced) this.rig.kick(performance.now(), dirX, dirZ, strengthPx, durationMs, 0);
    };
    this.fxHost = {
      boneWorld: (unitId, bone, out) => this.units.boneWorld(unitId, bone, out),
      drawChargeGlow: (x, h, y, color, _accent, scale, level) => this.vfx.chargePulse(x, h, y, color, scale, level),
    };
    this.timeline = new Timeline(m.tickRate, m.windowTicks);
    this.predictor = new Predictor(this.nav);
    this.hoverRing = new THREE.Mesh(
      new THREE.RingGeometry(0.85, 1, 40).rotateX(-Math.PI / 2),
      new THREE.MeshBasicMaterial({ color: MARKER_ATTACK, transparent: true, opacity: 0.9, ...groundRingDepth }),
    );
    this.hoverRing.visible = false;
    this.hoverRing.renderOrder = 2;
    this.scene.add(this.hoverRing);

    this.preview = createPreview(m.balance, m.pricing, m.windowTicks, m.mode.teamSize);
    this.book = new ProgramBook(m.balance);
    this.visuals = new ProgramVisuals(this.book, this.preview);
    this.holo = new Holograms(this.scene);
    this.marks = new StatusMarks(this.overlay);
    this.scriptOverlay = new ScriptOverlayView(this.overlay);
    this.fx = new ProgramFx(this.holo, this.marks, this.book, this.units.fieldKit, this.match.windowTicks, id => this.units.figureOf(id)?.barLift ?? 0);
    this.fx.attachBolt = (key, owner, bolt) => this.programBolt(key, owner, bolt);
    this.fx.buffTicks = this.objRules.buffTicks ?? {};
    const ownFigure = m.roster[m.seat]?.figure ?? null;
    this.ownTelegraphPlain = heroKitReplaces(ownFigure, "telegraphFill");
    this.attackPred = new AttackPredictor(this.scene, m.balance.operative.attack.projectileSpeed, m.windowTicks, TEAM_COLOR[m.team], m.tickRate, ownFigure);
    this.castPred = new CastPredictor({
      tickRate: m.tickRate,
      windowTicks: m.windowTicks,
      lineClear: (ax, ay, bx, by) => this.nav.lineOfSight(ax, ay, bx, by),
      width: m.map.width,
      height: m.map.height,
    });
    this.gate = new ActionGate(m.windowTicks);
    this.revealTicks = Math.round((m.balance.operative.revealAfterActSeconds ?? 2) * m.tickRate);
    this.hud = new Hud(hudRoot, m, this.keys, {
      backToLobby: () => this.opts.onLeave(),
      toggleShop: (open) => this.toggleShop(open),
      shopOpen: () => this.shop.open,
      toggleMenu: () => this.toggleMenu(),
      menuOpen: () => this.menu !== null,
      visual: (def) => this.visuals.of(def),
    });
    const layout = this.hud.transients;
    this.matchAudio = this.audio
      ? new MatchAudioBridge({
          audio: this.audio,
          match: m,
          settings: this.settings,
          transients: layout,
          infoOf: (seat, prog) => this.infoOf(seat, prog),
          lookOf: (casterId, prog) => this.lookOf(casterId, prog),
          seatOfEntity: (id) => this.seatOf(id),
          lastPos: (id) => this.lastPos.get(id),
        })
      : null;
    this.moveGuide = moveGuideProgress.completed() ? null : { model: new MoveGuideModel(), view: new MoveGuide() };
    if (this.moveGuide) layout.mount("move", this.moveGuide.view.label);
    this.effects = new Effects(this.scene, this.overlay, this.hud.creditAnchor);
    if (this.laneGuide) {
      this.firstProgramGuide = { state: "waiting", view: new FirstProgramGuide(this.keys.label("shop")) };
      layout.mount("firstProgram", this.firstProgramGuide.view.label);
      if (!this.firstCastDone) {
        this.firstCastGuide = new FirstCastGuide();
        layout.mount("firstCast", this.firstCastGuide.panel);
      }
      layout.mount("followLane", this.laneGuide.view.follow);
    }
    this.bar = new ActionBar(hudRoot, this.keys, this.visuals, this.hud.programs, layout);
    // The Uplink every Operative holds (balance `innateUplink`, null where the switch is off) has a slot of its own.
    this.bar.setUplink(this.book.uplink?.def ?? null);
    this.bar.onSlotClick = (slot) => (slot === ActionBar.UPLINK_SLOT ? this.uplink(performance.now()) : this.slotClicked(slot));
    this.autoBuy = startAutoBuy(m, this.preview, cmd => this.send(cmd), t => this.hud.toast(t));
    this.shop = new Shop(hudRoot, m, this.visuals, this.preview, {
      autoBuy: this.autoBuy,
      send: cmd => this.send(cmd), toast: t => this.hud.toast(t),
      slots: this.bar.slots, slotKey: i => this.keys.label(ActionBar.actionOf(i)),
    }, this.keys.label("shop"), this.keys.label("uplink"));
    this.recap = new DeathRecap(hudRoot, m);
    window.addEventListener("keydown", this.onShift);
    window.addEventListener("keyup", this.onShift);
    this.minimap = new Minimap(this.hud.mapDock, m.map, this.nav, this.fog, {
      look: (x, y) => {
        this.locked = false;
        this.rig.jumpTo(x, y);
      },
      move: (x, y) => this.orderMove(x, y, true, performance.now()),
    });
    this.input = new Input(this.canvas, this.keys, {
      pointerDown: (b, t) => this.pointerDown(b, t),
      pointerUp: (b) => {
        if (b === 2) this.rightDrag = null;
      },
      action: (a, down, t) => this.action(a, down, t),
      scriptKeyDown: (code, shift) => this.scripts?.keyDown(code, shift) ?? null,
      scriptKeyUp: (action) => this.scripts?.keyUp(action),
      wheel: (d) => this.rig.zoom(d),
      cancel: () => {
        this.shiftHeld = false;
        this.bar.setLayer(false);
        this.aMode = false;
        this.rightDrag = null;
        this.cancelAim();
      },
      capture: () => this.settings.mouseCapture,
      suspended: () => !this.live || this.menu !== null || this.shop.open || this.ended,
      shopOpen: () => this.shop.open,
    });
    const spawn = m.map.bases.find((b) => b.team === m.team)?.spawns[m.roster.filter((r) => r.team === m.team).findIndex((r) => r.seat === m.seat)];
    if (spawn) this.rig.jumpTo(spawn.x, spawn.y);
    this.stopWatchingViewport = watchViewport(this.root, low, viewport => {
      this.renderer.setDrawingBufferSize(viewport.width, viewport.height, viewport.pixelRatio);
      this.bloom?.resize(viewport.bufferWidth, viewport.bufferHeight);
      this.streetOptics?.resize(viewport.bufferWidth, viewport.bufferHeight);
      this.actorRim?.resize(viewport.bufferWidth, viewport.bufferHeight);
      this.rig.setAspect(viewport.aspect);
      outlineUniforms.resolution.value.set(viewport.bufferWidth, viewport.bufferHeight);
    }, () => this.input.resize());
    this.precompileMatch();
    // The script of this match: its commands take the hand's path, its panel sits in the HUD.
    this.scripts = opts.scripts ?? null;
    this.scripts?.attach(this.hud.mapDock, {
      submit: (cmd) => this.foreignCommand(cmd, "script"),
      resume: (cmd) => void this.foreignCommand(cmd, "resume"),
      toast: (text) => this.hud.toast(text),
      halted: (text) => this.hud.scriptHalted(text),
    }, this.keys.label("pauseScripts"));
    this.soundsLoaded = this.matchAudio?.loaded ?? Promise.resolve();
    document.addEventListener("visibilitychange", this.onVisibility);
    if (!document.hidden) this.raf = requestAnimationFrame(this.frame);
  }

  get worldBuilt(): boolean {
    return this.world === null || this.worldSettled;
  }

  draw(): void {
    this.drawing = true;
  }

  warmUp(): void {
    if (this.stand || this.warmFrames > 0) return;
    this.drawing = true;
    const world = this.world;
    const units = world ? neededFor(this.match.map).units.flatMap((name) => world.unit(name) ?? []) : [];
    const cast = this.match.roster.map((r) => ({ figure: r.figure, team: r.team }));
    this.stand = new WarmStand(this.scene, this.rig.focusX, this.rig.focusY, this.figures, cast, units, this.outlinesOn);
  }

  startClock(at: number, anchored: boolean): void {
    this.goAt = at;
    if (anchored) this.timeline.anchor(0, at);
  }

  drawMapPreview(canvas: HTMLCanvasElement): void {
    paintMapPreview(canvas, this.match.map, this.nav.grid, this.fog);
  }

  /** The clock runs: the controls go live and the script gets the view it has waited for. */
  private goLive(): void {
    this.live = true;
    this.input.request();
    const held = this.heldView;
    this.heldView = null;
    if (held) this.scripts?.onView(held, performance.now());
  }

  /** True once the end screen is up. */
  get ended(): boolean {
    return this.hud.ended;
  }

  private get width(): number {
    return this.canvas.clientWidth || window.innerWidth;
  }

  private get height(): number {
    return this.canvas.clientHeight || window.innerHeight;
  }

  // -------------------------------------------------------------------------------------------------------------
  // Messages

  onMessage(msg: ServerMessage): void {
    if (msg.t === "view") this.onView(msg);
    else if (msg.t === "ack") {
      const sent = this.sentAt.get(msg.n);
      if (sent !== undefined) {
        this.stats.ackMs.push(performance.now() - sent);
        this.sentAt.delete(msg.n);
      }
      const applies = effectTick(msg.w, this.match.windowTicks);
      this.moveGuide?.model.ack(msg.n, applies, msg.q);
      this.predictor.ack(msg.n, applies, msg.q);
      this.orders.ack(msg.n, applies);
      this.shop.onAck(msg.n, msg.q);
      this.autoBuy?.onAck(msg.n, msg.q);
      this.castPred.ack(msg.n, applies, msg.w);
      for (const oc of this.omaCasts) {
        if (oc.n !== msg.n) continue;
        oc.appliesTick = applies;
        oc.targetTick = oc.isDash
          ? omaDashLaunchRenderTick(oc.sentEstTick, oc.appliesTick, oc.windupTicks, this.match.windowTicks)
          : omaCastTargetRenderTick({
              sentEstTick: oc.sentEstTick,
              appliesTick: oc.appliesTick,
              damageTick: oc.damageTick,
              windupTicks: oc.windupTicks,
              windowTicks: this.match.windowTicks,
            });
        if (!oc.isDash) this.castPred.setRenderHitTick(oc.n, oc.targetTick);
      }
      this.seqOfN.set(msg.n, msg.q);
      this.nOfSeq.set(msg.q, msg.n);
      if (this.nOfSeq.size > 400) this.nOfSeq.delete(this.nOfSeq.keys().next().value as number);
      if (this.seqOfN.size > 400) this.seqOfN.delete(this.seqOfN.keys().next().value as number);
      for (const c of this.sentCasts) if (c.n === msg.n) c.seq = msg.q;
      for (const d of this.gate.ack(msg.n, msg.w)) this.actionDropped(d.n, d.kind);
      this.flushHeld();
      // The window the server put a script's command into, against the window it was decided for.
      this.scripts?.onAck(msg.n, msg.w);
    } else if (msg.t === "error" && msg.n !== undefined) {
      this.predictor.refused(msg.n);
      this.orders.forget(msg.n);
      this.shop.onRefused(msg.n);
      this.autoBuy?.onRefused(msg.n, performance.now());
      this.attackPred.refused(msg.n, performance.now());
      this.gate.forget(msg.n);
      this.castRefused(msg.n, msg.code === "rateLimited" ? "Too many commands" : "Command refused");
      this.scripts?.onRefused(msg.n);
      if (msg.code === "rateLimited" && !this.foreign.has(msg.n)) this.hud.toast("Too many commands");
    } else if (msg.t === "start") {
      // Reconnected: a full view follows.
      this.decoder.reset();
    }
  }

  private onView(msg: ViewMessage): void {
    const view = this.decoder.apply(msg);
    if (!view) return;
    const now = performance.now();
    // The script gets the server's view first and as it came (never the prediction below); it works in its
    // worker while this page takes the view in. Before the clock it waits with the hand.
    if (this.live) this.scripts?.onView(view, now);
    else this.heldView = view;
    this.shotContacts.observe(this.latest, view);
    this.timeline.push(view, now);
    if (this.moveGuide && (this.moveGuide.model.observe(this.latest?.self, view) || this.moveGuide.model.walked(this.latest?.self, view.self))) {
      moveGuideProgress.complete();
      this.moveGuide.view.remove();
      this.moveGuide = null;
    }
    this.latest = view;
    if (this.firstProgramGuide) this.firstProgramGuide.state = firstProgramGuideState(this.firstProgramGuide.state, view.self);
    this.laneGuide?.model.observe(view.self);
    if (this.laneGuide?.model.finished) {
      this.laneGuide.view.remove();
      this.laneGuide = undefined;
    }
    this.predictor.onView(view);
    this.fog.compute(view);
    if (this.fogFirst) {
      this.fog.ease(0, true);
      this.fogFirst = false;
    }
    // The own figure falls when the view says so (the death event at render time comes later, when the figure is
    // gone already) and gets up when the view brings it back.
    if (this.wasAlive === true && !view.self.alive) {
      this.uplinkTracker.noteDeath(view.self.id);
      this.operativeDown(view.self.id, view.self.x, view.self.y, TEAM_COLOR[view.team], now);
    }
    if (this.wasAlive === false && view.self.alive) {
      this.units.respawn(view.self.id);
      if (!heroKitReplaces(this.figureIdOfEntity(view.self.id), "respawnColumn")) this.vfx.respawn(view.self.x, view.self.y, TEAM_COLOR[view.team]);
      {
        this.sudoFx.onRespawn(this.figureIdOfEntity(view.self.id), now / 1000, view.self.x, view.self.y, TEAM_COLOR[view.team]);
      }
      this.matchAudio?.onOwnRespawn();
    }
    this.wasAlive = view.self.alive;
    // One camera rule for all discontinuous relocations (Uplink, respawn, teleports, swaps, portals, rewinds).
    const ownSample: OwnMotionSample = { tick: view.tick, x: view.self.x, y: view.self.y, alive: view.self.alive };
    const relocation = detectOwnRelocation(this.lastOwnServer, ownSample, this.match.tickRate);
    this.lastOwnServer = ownSample;
    if (relocation) {
      this.rig.focusOnRelocation(relocation.toX, relocation.toY);
    }
    this.matchAudio?.onView(view);
    const probe = this.pendingMoveProbe;
    if (probe && Math.hypot(view.self.x - probe.x, view.self.y - probe.y) > 0.05) {
      this.stats.inputToServerMove.push(now - probe.t0);
      this.pendingMoveProbe = null;
    }
    // Events: own feedback now, everything that shows in the world at render time.
    this.castPred.onView(view, this.timeline.now(now), now);
    this.gate.prune(this.timeline.now(now));
    this.recap.record(view, view.events);
    const changes = view.events.filter(e => e.type === "structure" && e.change !== "restored");
    this.contactViews.push(view, now, changes.length ? Math.max(...changes.map(e => e.tick)) : view.tick);
    const creditAt = creditSources(view, this.match.map);
    for (const ev of view.events) {
      if (ev.type === "damage" && ev.attacker === view.self.id && ev.program) this.programHits.push({ program: ev.program, amount: ev.amount, tick: ev.tick });
      if (ev.type === "death") {
        if (this.isOperative(ev.entity)) {
          this.uplinkTracker.noteDeath(ev.entity);
        }
        this.deadUnits.add(ev.entity);
        if (this.deadUnits.size > 200) this.deadUnits.delete(this.deadUnits.values().next().value as number);
      }
    }
    if (this.programHits.length > 200) this.programHits.splice(0, this.programHits.length - 200);
    for (const ev of view.events) {
      if (ev.type === "rejected") {
        this.predictor.rejected(ev.seq);
        const n = this.nOfSeq.get(ev.seq);
        if (ev.command === "cast") {
          if (n !== undefined) this.castRefused(n, CAST_REASON_TEXT[ev.reason] ?? ev.reason, ev.reason);
          continue;
        }
        if (ev.command === "commit") {
          this.shop.onEvent(ev, view);
          this.autoBuy?.onEvent(ev, view.self.credits, performance.now());
          this.matchAudio?.onShopEvent("insufficient");
          continue;
        }
        if ((ev.command === "attack" || ev.command === "attackMove") && n !== undefined) this.attackPred.refused(n, now);
        // A refusal of a script's command is the script's to read (it gets the same event), not a toast.
        const text = n !== undefined && this.foreign.has(n) ? undefined : REJECT_TEXT[ev.reason];
        if (text) this.hud.toast(text);
        continue;
      }
      if (ev.type === "purchase" || ev.type === "quote") {
        this.shop.onEvent(ev, view);
        this.autoBuy?.onEvent(ev, view.self.credits, performance.now());
        if (ev.type === "purchase") {
          this.matchAudio?.onShopEvent("purchase");
          if (view.self.alive) this.vfx.purchase(this.predictor.visualX, this.predictor.visualY);
        } else {
          this.matchAudio?.onShopEvent(ev.ok ? "quote_ok" : "insufficient");
        }
        continue;
      }
      const s: ScheduledEvent = { tick: ev.tick, ev };
      if (ev.type === "damage" && ev.program && ev.attacker !== null && ev.sourceKind === "program") {
        const ip = this.timeline.at(ev.tick);
        const bodies = ip ? interpolate(ip) : [];
        const caster = bodies.find(b => b.e.id === ev.attacker);
        const target = bodies.find(b => b.e.id === ev.target);
        if (caster && target) {
          const info = this.infoOf(this.seatOf(ev.attacker), ev.program);
          const lethal = view.events.some(e => e.type === "death" && e.entity === ev.target);
          if (directStrike(info)) {
            const dist = Math.hypot(target.x - caster.x, target.y - caster.y);
            const rawTicks = Math.min(0.18, dist / 44) * this.match.tickRate;
            const ticks = this.figureIdOfEntity(ev.attacker) === "oma" ? Math.max(0.55, Math.min(0.85, rawTicks)) : rawTicks;
            if (!lethal) s.tick += ticks;
            s.tracer = { start: s.tick - ticks };
          } else if (!lethal) {
            const travel = dashTravel(info, { ...caster, radius: caster.e.radius }, { ...target, radius: target.e.radius });
            s.tick += travel * this.match.tickRate;
            if (travel > 0) s.dashDeadline = s.tick + this.timeline.windowTicks + 1;
          }
        }
      }
      if (ev.type === "death") for (const queued of this.queue) {
        if (queued.ev.type === "damage" && queued.ev.target === ev.entity) {
          queued.tick = Math.min(queued.tick, ev.tick);
          delete queued.dashDeadline;
        }
      }
      if (ev.type === "credits") s.creditAt = creditAt.get(ev);
      if (ev.type === "attack" && ev.attacker === view.self.id && this.attackPred.confirm(ev.target, ev.tick)) s.predicted = true;
      if (ev.type === "cast" && ev.caster === view.self.id) {
        if (!this.firstCastDone && ev.program !== this.bar.uplinkId) {
          this.firstCastDone = true;
          firstCastProgress.complete();
        }
        const c = this.sentCasts.find((x) => !x.seen && x.program === ev.program);
        if (c) {
          c.seen = true;
          this.stats.castReleaseToServer.push(now - c.at);
          s.sent = c;
        }
        if (this.castPred.confirm(ev)) s.predictedCast = true;
        for (const oc of this.omaCasts) {
          if (oc.program !== ev.program || oc.appliesTick !== null) continue;
          oc.appliesTick = ev.tick;
          oc.targetTick = oc.isDash
            ? omaDashLaunchRenderTick(oc.sentEstTick, oc.appliesTick, oc.windupTicks, this.match.windowTicks)
            : omaCastTargetRenderTick({
                sentEstTick: oc.sentEstTick,
                appliesTick: oc.appliesTick,
                damageTick: oc.damageTick,
                windupTicks: oc.windupTicks,
                windowTicks: this.match.windowTicks,
              });
          if (!oc.isDash) this.castPred.setRenderHitTick(oc.n, oc.targetTick);
          break;
        }
      }
      if (ev.type === "damage" && ev.attacker === view.self.id && ev.sourceKind === "basicAttack") this.attackPred.scheduleHit(ev.target, ev.tick);
      if (ev.type === "damage" && ev.attacker === view.self.id && ev.sourceKind === "program" && ev.program) {
        this.castPred.scheduleHit(ev.program, ev.target, ev.tick);
        for (const oc of this.omaCasts) {
          if (oc.isDash || oc.useEst || oc.program !== ev.program || oc.damageTick !== null) continue;
          oc.damageTick = ev.tick;
          oc.targetTick = omaCastTargetRenderTick({
            sentEstTick: oc.sentEstTick,
            appliesTick: oc.appliesTick,
            damageTick: oc.damageTick,
            windupTicks: oc.windupTicks,
            windowTicks: this.match.windowTicks,
          });
          this.castPred.setRenderHitTick(oc.n, oc.targetTick);
          break;
        }
      }
      if (ev.type === "lastHit") {
        const amount = droneLastHitReward(ev);
        if (amount !== null) {
          const target = ev.target === null ? undefined : this.lastPos.get(ev.target);
          s.droneRewardShown = this.effects.showOffscreenDroneReward(amount, target, this.rig, this.width, this.height);
        }
      }
      this.queue.push(s);
    }
    for (const item of this.queue) {
      if (item.ev.type !== "castEnded" || item.ev.reason !== "interrupted") continue;
      if (this.ownProgram(view, item.ev.program)?.recall) {
        item.interruptContact ??= interruptingContact(this.queue, view.self.id, item.ev.tick);
        if (item.interruptContact) item.tick = item.interruptContact.tick;
      }
    }
    this.attackPred.onView(view);
    if (view.self.shield > this.omaLastShield + 1e-3 && this.omaCasts.length > 0) {
      for (const oc of this.omaCasts) {
        if (!oc.isDash && oc.useEst) {
          oc.targetTick = Math.min(oc.targetTick, view.tick);
          this.castPred.setRenderHitTick(oc.n, oc.targetTick);
        }
      }
    }
    this.omaLastShield = view.self.shield;
    this.queue.sort((a, b) => a.tick - b.tick);
    this.followAttackMove(view);
    // After a script's shot the hand's standing order is given again (src/scripts/handOrder.ts).
    this.scripts?.afterView(view);
    if (view.winner !== null && !this.hud.ended) {
      const core = view.structures.find(s => s.kind === "core" && s.status === "destroyed");
      const fall = core && this.queue.find(q => q.ev.type === "structure" && q.ev.structure === core.id && q.ev.change === "destroyed");
      const visibleFall = core && fall && (core.visible || this.fog.at(core.x, core.y) > 0.5) && this.rig.toScreen(core.x, 2, core.y, this.width, this.height).visible;
      const delay = visibleFall ? Math.max(0, (fall.tick - this.timeline.renderTick(now)) / this.match.tickRate * 1000) + 800 : 0;
      this.hud.showEnd(view, delay);
    }
  }

  /** A cast the server or the core refused: the charge shown as spent comes back, and the reason is said. */
  private castRefused(n: number, text: string, reason?: string): void {
    this.castPred.takeBack(n, performance.now());
    if (this.omaCasts.length > 0) this.omaCasts = this.omaCasts.filter((oc) => oc.n !== n);
    if (this.latest) this.units.takeBack(this.latest.self.id);
    this.gate.forget(n);
    this.orders.forget(n);
    const i = this.sentCasts.findIndex((c) => c.n === n);
    if (i < 0) return;
    const c = this.sentCasts[i];
    this.sentCasts.splice(i, 1);
    this.predictedStage.delete(c.program);
    // A queued cast the core still found out of range (the unit walked on): walk on and try again.
    if (reason === "outOfRange" && c.queued && this.castQueue.requeue(c.queued, this.orderStamp)) {
      const s = this.spent.get(c.program);
      if (s) {
        s.charges = Math.max(0, s.charges - 1);
        if (s.charges === 0) this.spent.delete(c.program);
      }
      return;
    }
    const s = this.spent.get(c.program);
    if (s) {
      s.charges = Math.max(0, s.charges - 1);
      if (s.charges === 0) this.spent.delete(c.program);
    }
    if (!this.foreign.has(n)) this.hud.toast(text);
  }

  /**
   * The choice of a target on guard and in an attack-move is the core's: when the server's Operative takes a target,
   * the prediction follows it; when the target is gone and the server walks on to an attack-move's point, the
   * prediction walks on too; when the server let the target go, the prediction stands.
   */
  private followAttackMove(view: PlayerView): void {
    const step = followAttackMove(view.self, view.tick, this.estNow(), this.orders, this.predictor);
    if (step?.kind === "attack") {
      this.predictor.adoptAttack(step.target);
      this.attackPred.setOrder(-1);
    } else if (step?.kind === "move") {
      this.predictor.adoptMove(step.x, step.y);
    } else if (step?.kind === "stand") {
      this.predictor.endOrder();
    }
  }

  // -------------------------------------------------------------------------------------------------------------
  // Orders

  private estNow(): number {
    return this.timeline.now(performance.now());
  }

  private send(cmd: Parameters<Net["command"]>[0]): number {
    const n = this.net.command(cmd);
    this.sentAt.set(n, performance.now());
    if (this.sentAt.size > 200) this.sentAt.delete(this.sentAt.keys().next().value as number);
    this.noteOrigin(n, cmd);
    return n;
  }

  /**
   * Every command passes here once, when it is given: a hand's command is told to the script side (the hand's
   * second of priority, its standing order); a command of the script or of the client is remembered as foreign.
   */
  private noteOrigin(n: number, cmd: Command): void {
    if (cmd.type === "move" || cmd.type === "stop" || cmd.type === "attack" || cmd.type === "attackMove") this.orders.ordered(n, this.estNow());
    if (this.origin === "hand") {
      this.scripts?.manual(cmd);
      return;
    }
    this.foreign.add(n);
    if (this.foreign.size > 400) this.foreign.delete(this.foreign.values().next().value as number);
  }

  /**
   * A command that does not come from the hand: the script's, or the hand's own earlier order given again after a
   * script's shot. It takes the hand's path: the same connection and numbering, the prediction of the own
   * Operative (it walks, shoots and casts on screen in the frame the command goes out), the action gate's
   * bookkeeping. What it leaves out is what belongs to a hand: markers on the ground, toasts, the snap of a click
   * to the nearest reachable point, and the wait of the action gate (a script answers once per window, and its
   * host holds it back after a hand's cast). The command itself is sent as the script wrote it;
   * the server checks it like any other. Returns the command number, or null if there is no match to send it to.
   */
  private foreignCommand(cmd: Command, origin: "script" | "resume"): number | null {
    const v = this.latest;
    if (!v || this.hud.ended || this.disposed) return null;
    const before = this.origin;
    this.origin = origin;
    try {
      const est = this.estNow();
      switch (cmd.type) {
        case "move": {
          this.castPred.ownerActed(est);
          const n = this.send(cmd);
          if (v.self.alive) this.predictor.issueMove(n, cmd.x, cmd.y, est);
          return n;
        }
        case "stop": {
          this.castPred.ownerActed(est);
          const n = this.send(cmd);
          this.predictor.issueStop(n, est);
          this.attackPred.setOrder(n);
          return n;
        }
        case "attackMove": {
          this.castPred.ownerActed(est);
          const n = this.send(cmd);
          this.attackPred.setOrder(n);
          if (cmd.target !== undefined && this.lookup(cmd.target)) this.predictor.issueAttack(n, cmd.target, est);
          else if (v.self.alive) this.predictor.issueMove(n, cmd.x, cmd.y, est);
          return n;
        }
        case "attack": {
          this.castPred.ownerActed(est);
          const n = this.sendAction("attack", cmd);
          // The same order again (scripts repeat it until the shot leaves) keeps the prediction as it is.
          if (this.predictor.mode !== "attack" || this.predictor.target !== cmd.target) this.predictor.issueAttack(n, cmd.target, est);
          this.attackPred.setOrder(n);
          return n;
        }
        case "cast":
          return this.foreignCast(cmd, v);
        case "cancel": {
          this.castPred.ownerActed(est);
          return this.send(cmd);
        }
        default:
          // quote, commit: the shop's commands; nothing to predict.
          return this.send(cmd);
      }
    } finally {
      this.origin = before;
    }
  }

  /**
   * A script's cast. If the client knows the Program and sees nothing against the cast (charge, resources, not
   * stunned, not casting already), it is predicted like a hand's: wind-up, shot or zone, the figure's clip, the
   * slot's flash. Otherwise it is only sent, and the server's answer is what shows.
   */
  private foreignCast(cmd: Extract<Command, { type: "cast" }>, v: PlayerView): number {
    // A Program of the build, or the innate Uplink (scripts cast it by its id: retreat.uplink).
    const info = this.ownProgram(v, cmd.program);
    if (!info || info.kind === "passive" || !v.self.alive) return this.sendAction("cast", cmd);
    const s = v.self;
    const stage = this.stageNow(info.id, info).stage;
    const found = cmd.target !== undefined ? this.lookup(cmd.target) : null;
    const target = cmd.target !== undefined && found ? { id: cmd.target, x: found.x, y: found.y, radius: found.radius, team: "", kind: "" } : null;
    const ready =
      readiness({
        info,
        sx: this.predictor.x,
        sy: this.predictor.y,
        selfId: s.id,
        selfRadius: s.radius,
        myTeam: v.team,
        cx: cmd.x ?? s.x,
        cy: cmd.y ?? s.y,
        hovered: null,
        charges: this.chargesOf(info.id),
        bandwidth: s.bandwidth,
        energy: s.energy,
        integrity: s.integrity,
        credits: s.credits,
        disabled: s.disabled,
        rooted: s.rooted,
        busy: (s.casting !== null && s.casting.kind === "windup") || this.estNow() < Math.max(this.castPred.busyUntil(), this.castPred.serverBusyUntil()),
        stage,
      }) === null && (cmd.target === undefined || target !== null);
    if (!ready) return this.sendAction("cast", cmd);
    return this.sendCast(this.bar.slotOf(info.id), info, { cmd, reason: null, shapes: [], target }, stage, performance.now());
  }

  /**
   * Sends an action (attack or cast), or holds it while an own cast still waits for its window boundary, so that
   * the core does not drop that cast for this action (actionGate.ts). A held cast replaces an earlier held cast, a
   * held attack an earlier held attack. Returns the command number either way.
   */
  private sendAction(kind: ActionKind, cmd: Command): number {
    const est = this.estNow();
    // A script's action is never held. It answers once per window, so its actions fall into different windows by
    // themselves; its host keeps it quiet for three windows after a hand's cast, so it cannot replace a hand's cast
    // that still waits; and holding it would move it out of the window it was decided for.
    if (this.origin !== "hand" || (!this.gate.castOpen(est) && this.heldCast === null)) {
      const n = this.send(cmd);
      this.gate.note(n, kind, est);
      this.rememberAction(n, cmd);
      return n;
    }
    const n = this.net.reserve();
    this.noteOrigin(n, cmd);
    this.rememberAction(n, cmd);
    if (kind === "cast") {
      if (this.heldCast) this.castRefused(this.heldCast.n, "Replaced by the next cast");
      this.heldCast = { n, cmd };
    } else {
      this.dropHeldAttack();
      this.heldAttack = { n, cmd };
    }
    return n;
  }

  private rememberAction(n: number, cmd: Command): void {
    this.actionCmds.set(n, cmd);
    if (this.actionCmds.size > 64) this.actionCmds.delete(this.actionCmds.keys().next().value as number);
  }

  /** Sends held actions whose turn has come: the cast once no earlier cast waits, the attack after it. */
  private flushHeld(): void {
    const est = this.estNow();
    if (this.heldCast && !this.gate.castOpen(est)) {
      const h = this.heldCast;
      this.heldCast = null;
      this.net.commandAs(h.n, h.cmd);
      this.sentAt.set(h.n, performance.now());
      this.gate.note(h.n, "cast", est);
    }
    if (this.heldAttack && !this.heldCast && !this.gate.castOpen(est)) {
      const h = this.heldAttack;
      this.heldAttack = null;
      this.net.commandAs(h.n, h.cmd);
      this.sentAt.set(h.n, performance.now());
      this.gate.note(h.n, "attack", est);
    }
  }

  /** A held attack is no longer wanted (a newer order came): it is never sent. */
  private dropHeldAttack(): void {
    const h = this.heldAttack;
    if (!h) return;
    this.heldAttack = null;
    this.predictor.refused(h.n);
    this.attackPred.refused(h.n, performance.now());
  }

  /**
   * The core dropped action `n` for a later action in the same window. A cast is taken back; an attack that is
   * still the order in force is sent again (it waits for the cast's window).
   */
  private actionDropped(n: number, kind: ActionKind): void {
    if (kind === "cast") {
      this.castRefused(n, "Replaced by a later order in the same moment");
      return;
    }
    const cmd = this.actionCmds.get(n);
    if (!cmd || this.attackPred.currentOrder !== n || this.heldAttack) return;
    const again = this.net.reserve();
    this.predictor.renumber(n, again);
    this.attackPred.renumber(n, again);
    this.rememberAction(again, cmd);
    this.heldAttack = { n: again, cmd };
  }

  /** Move to a ground point. Points inside walls snap to the nearest place the server will route to. */
  private orderMove(x: number, y: number, marker: boolean, t0: number, internal = false): void {
    const v = this.latest;
    if (!v || !v.self.alive) return;
    const p = this.nav.reachable(this.predictor.x, this.predictor.y, x, y, this.predictor.radius);
    if (!p) {
      if (marker) this.effects.refusedMarker(x, y);
      return;
    }
    // A move of the player's own ends a queued cast; the walk into range of that cast does not.
    if (!internal) {
      this.movementOrdered();
      this.laneGuide?.model.ordered(v.self);
    }
    const n = this.send({ type: "move", x: p.x, y: p.y });
    // The walk is the order in force: an attack the core dropped for a cast is not sent again behind it.
    this.attackPred.setOrder(n);
    const routed = this.predictor.issueMove(n, p.x, p.y, this.estNow());
    if (!internal && routed) this.moveGuide?.model.ordered(n, this.predictor.route);
    if (marker) {
      this.effects.moveMarker(p.x, p.y);
      this.pendingFrameInput = t0;
      // Measured only from standstill, where the first server-side movement is unambiguous.
      if (!this.pendingMoveProbe && !v.self.moving && v.self.order === "none") this.pendingMoveProbe = { t0, x: v.self.x, y: v.self.y, n };
    }
  }

  private orderAttack(target: Pickable, allowOwn: boolean, t0: number): void {
    const v = this.latest;
    if (!v || !v.self.alive) return;
    this.orderStamp++;
    this.cancelQueuedCast(null);
    this.castPred.ownerActed(this.estNow());
    const n = this.sendAction("attack", allowOwn ? { type: "attack", target: target.id, allowOwn: true } : { type: "attack", target: target.id, keep: true });
    this.predictor.issueAttack(n, target.id, this.estNow());
    this.attackPred.setOrder(n);
    this.measureAttackClick(t0, target, n);
    const id = target.id;
    this.effects.attackMarker(target.radius, () => this.lastPos.get(id) ?? null);
    this.pendingFrameInput = t0;
  }

  /**
   * The click-to-shot measurements count only clicks on a target that is in range with the attack ready, where
   * the shot can leave at once; clicks that first walk or wait for the attack would measure the walk.
   */
  private measureAttackClick(t0: number, target: Pickable, n: number): void {
    const v = this.latest;
    if (!v) return;
    const reach = this.predictor.range + target.radius;
    const inRange = Math.hypot(target.x - this.predictor.x, target.y - this.predictor.y) <= reach;
    const ready = v.self.attackReadyIn - (this.estNow() - v.tick) <= 0;
    if (!inRange || !ready) {
      this.attackClick = null;
      this.pendingShotClick = null;
      return;
    }
    this.attackClick = { at: t0, target: target.id, n };
    this.pendingShotClick = t0;
  }

  /** A move, stop or attack-move: a held attack and a queued cast are no longer wanted; a channel ends. */
  private movementOrdered(): void {
    this.orderStamp++;
    this.dropHeldAttack();
    this.cancelQueuedCast(null);
    this.castPred.ownerActed(this.estNow());
  }

  /**
   * An own cast (command `n`) that takes the Operative away, a dash, leap or blink: the core ends every order
   * given before it (sim programs/move.ts), so nothing here may bring the old target or the old walk back. A
   * held attack is not sent, an attack the core dropped for this cast is not sent again, the prediction stops
   * chasing and walking in this frame, stale views do not steer it, and the hand's earlier order is not given
   * again after a script's shot. Orders given after the cast count as always.
   */
  private escaped(n: number): void {
    this.dropHeldAttack();
    this.attackPred.setOrder(n);
    this.predictor.endOrder();
    this.orders.ordered(n, this.estNow());
    if (this.origin === "hand") this.scripts?.escaped();
  }

  private orderStop(): void {
    this.movementOrdered();
    const n = this.send({ type: "stop" });
    this.predictor.issueStop(n, this.estNow());
    this.attackPred.setOrder(n);
  }

  private pickableOf(e: EntityView, myTeam: TeamName): Pickable {
    const pos = this.lastPos.get(e.id);
    const key = e.kind === "drone" || (e.kind === "neutral" && e.subtype === "wrecker") ? e.subtype : e.kind;
    return {
      id: e.id,
      x: pos?.x ?? e.x,
      y: pos?.y ?? e.y,
      // A Sensor is small and hovers: it is clicked on its disc, a little more generously than its body.
      radius: e.kind === "sensor" ? Math.max(e.radius, 0.55) : e.radius,
      height: HEIGHT[key] ?? 1,
      team: e.team,
      kind: e.kind,
      attackable: !e.inert && (e.team !== myTeam || e.kind === "drone"),
    };
  }

  private pickableOfStructure(s: StructureView): Pickable {
    return { id: s.id, x: s.x, y: s.y, radius: s.radius, height: HEIGHT[s.kind] ?? 5, team: s.team, kind: "structure", attackable: s.status === "up" && s.vulnerable };
  }

  /**
   * Attack-move: the core walks to the point and takes the targets (systems/orders.ts), so the client only sends
   * the command. With an enemy under the cursor, that enemy is named first. The prediction walks (or attacks the
   * named enemy) at once and follows the server's choices as they arrive (followAttackMove).
   */
  private orderAttackMove(x: number, y: number, t0: number, target: Pickable | null): void {
    const v = this.latest;
    if (!v || !v.self.alive) return;
    const p = this.nav.reachable(this.predictor.x, this.predictor.y, x, y, this.predictor.radius) ?? { x, y };
    const cmd: Command = target ? { type: "attackMove", x: p.x, y: p.y, target: target.id } : { type: "attackMove", x: p.x, y: p.y };
    this.movementOrdered();
    const n = this.send(cmd);
    this.attackPred.setOrder(n);
    if (target) {
      this.predictor.issueAttack(n, target.id, this.estNow());
      const id = target.id;
      this.effects.attackMarker(target.radius, () => this.lastPos.get(id) ?? null);
      this.measureAttackClick(t0, target, n);
    } else {
      this.predictor.issueMove(n, p.x, p.y, this.estNow());
    }
    this.effects.attackMoveMarker(p.x, p.y);
    this.pendingFrameInput = t0;
  }

  // -------------------------------------------------------------------------------------------------------------
  // Casting (quick cast at the cursor)

  private readonly onShift = (e: KeyboardEvent): void => {
    if (e.key !== "Shift") return;
    this.shiftHeld = e.type === "keydown";
    this.bar.setLayer(this.shiftHeld);
  };

  private programInSlot(slot: number): ProgramInfo | null {
    const v = this.latest;
    const id = this.bar.slots[slot];
    if (!v || !id) return null;
    return this.ownProgram(v, id);
  }

  private ownProgram(view: PlayerView, id: string): ProgramInfo | null {
    const borrowed = view.self.programs.find((state) => state.id === id)?.borrowed;
    return borrowed ? this.book.info(borrowed) : this.book.held(view.self.build.programs, id);
  }

  /** Charges the bar and the checks count with: the server's, minus casts it has not answered yet. */
  private chargesOf(id: string): number {
    const v = this.latest;
    const st = v?.self.programs.find((p) => p.id === id);
    if (!st) return 0;
    const s = this.spent.get(id);
    return Math.max(0, st.charges - (s && s.until > performance.now() ? s.charges : 0));
  }

  private aimInput(info: ProgramInfo): Parameters<typeof aimCast>[0] | null {
    const v = this.latest;
    const g = this.groundUnderMouse();
    if (!v || !g) return null;
    const s = v.self;
    const h = this.hovered;
    return {
      info,
      sx: this.predictor.visualX,
      sy: this.predictor.visualY,
      selfId: s.id,
      selfRadius: s.radius,
      myTeam: v.team,
      cx: g.x,
      cy: g.y,
      hovered: h ? { id: h.id, x: h.x, y: h.y, radius: h.radius, team: h.team, kind: h.kind } : null,
      charges: this.chargesOf(info.id),
      bandwidth: s.bandwidth,
      energy: s.energy,
      integrity: s.integrity,
      credits: s.credits,
      disabled: s.disabled,
      rooted: s.rooted,
      // Busy while the own wind-up or channel runs, in the prediction and on the server (a cast that arrives during
      // the server's wind-up is refused there).
      busy: (s.casting !== null && s.casting.kind === "windup") || this.estNow() < Math.max(this.castPred.busyUntil(), this.castPred.serverBusyUntil()),
      stage: this.stageNow(info.id, info).stage,
    };
  }

  /** A Program key went down: the preview appears in this frame and follows the cursor until the key comes up. */
  private beginAim(slot: number, t0: number): void {
    const v = this.latest;
    if (!v) return;
    const info = this.programInSlot(slot);
    if (!info) {
      this.hud.toast(emptySlotMessage(this.keys.label(ActionBar.actionOf(slot)), v.self.canShop, this.keys.label("shop")));
      return;
    }
    if (!v.self.alive) {
      this.hud.toast("Offline");
      return;
    }
    if (info.kind === "passive") {
      this.hud.toast(`${info.name} is passive: always on`);
      return;
    }
    this.aMode = false;
    this.aiming = { slot, info, pressedAt: t0 };
    this.bar.setAiming(slot);
    if (this.chargesOf(info.id) === 0) this.showChargeWait(info.id);
  }

  private cancelAim(): void {
    this.aiming = null;
    this.lastAim = null;
    this.bar.setAiming(-1);
  }

  /** The key came up (or the left button went down while aiming): cast at the cursor, confirmed in this frame. */
  private releaseAim(t0: number): void {
    const a = this.aiming;
    if (!a) return;
    if (this.pickFrame) this.hovered = this.pick(this.pickFrame.view, this.pickFrame.states);
    this.cancelAim();
    this.castNow(a.slot, a.info, t0);
  }

  private castNow(slot: number, info: ProgramInfo, t0: number): void {
    const input = this.aimInput(info);
    if (!input) return;
    this.orderStamp++;
    const r = aimCast(input);
    if (!r.cmd) {
      // A targeted Program out of reach: walk into range and cast there (queued cast), instead of refusing.
      if (r.reason === "outOfRange" && r.target) {
        this.queueCast(slot, info, r.target);
        return;
      }
      if (r.reason !== "noCharge" || !this.showChargeWait(info.id)) {
        this.hud.toast(CAST_REASON_TEXT[r.reason ?? ""] ?? "Cannot cast now");
      }
      return;
    }
    this.cancelQueuedCast(null);
    this.sendCast(slot, info, r, input.stage ?? 0, t0);
  }

  /** Sends a cast the aim allows, predicts it, and confirms it on screen in this frame. */
  private sendCast(slot: number, info: ProgramInfo, r: AimResult, stage: number, t0: number): number {
    const cmd = r.cmd;
    if (!cmd) return -1;
    const est = this.estNow();
    const n = this.sendAction("cast", cmd);
    const now = performance.now();
    this.sentCasts.push({ n, slot, program: info.id, at: t0, seq: null, seen: false, drawn: false, effect: false, object: false });
    if (this.sentCasts.length > 30) this.sentCasts.shift();
    if (info.maxCharges > 0 && stage === 0) {
      const s = this.spent.get(info.id);
      // Shown as spent until the server's charges have caught up (two windows and a margin).
      this.spent.set(info.id, { charges: (s && s.until > now ? s.charges : 0) + 1, until: now + ((this.match.windowTicks * 2 + 8) * 1000) / this.match.tickRate });
    }
    // The prediction: the wind-up starts now at the drawn Operative, and what the core will create follows.
    const target = r.target && cmd.target !== undefined ? { id: r.target.id, x: r.target.x, y: r.target.y, radius: r.target.radius } : null;
    const selfId = this.latest?.self.id;
    const st = info.stages[stage] ?? info.stages[0];
    if (st.shape.kind === "move") this.escaped(n);
    // A cast shows the figure from its wind-up on; the Uplink gives nothing away (spec v3 section 7, concealment).
    if (!info.recall) this.conceal.acted(est, this.revealTicks, this.ticks(info.castSeconds));
    const isDirect = directStrike(info);
    const isOmaSelf = selfId !== undefined && !info.recall && this.units.figureIdOf(selfId) === "oma";
    const isOmaDash = isOmaSelf && st.shape.kind === "move";
    const isOmaSynced = isOmaSelf && !isOmaDash && omaIsRenderSyncedCast(st.shape.kind, isDirect);
    const color = TEAM_COLOR[this.match.team];
    const ax = target ? target.x : (cmd.x ?? this.predictor.visualX + this.predictor.facingX);
    const ay = target ? target.y : (cmd.y ?? this.predictor.visualY + this.predictor.facingY);

    if (isOmaSynced && selfId !== undefined) {
      const useEst = st.shape.kind === "self" || (st.shape.kind === "nova" && info.look === "none");
      const windupTicks = this.ticks(info.castSeconds);
      const clkStart = useEst ? est : this.timeline.renderTick(now);
      const targetTick = omaCastTargetRenderTick({
        sentEstTick: est,
        appliesTick: null,
        damageTick: null,
        windupTicks,
        windowTicks: this.match.windowTicks,
      });
      this.castPred.begin(
        n,
        info,
        stage,
        { sx: this.predictor.x, sy: this.predictor.y, ax: cmd.x ?? this.predictor.x, ay: cmd.y ?? this.predictor.y, target, team: this.match.team },
        est,
        { startTick: clkStart, hitTick: targetTick, useEst },
      );
      const clip = castClipFor(st.shape.kind, st.aim) as CastClip;
      this.units.retimeCast(selfId, clip, Math.max(0.01, (targetTick - clkStart) / this.match.tickRate), now / 1000, true);
      this.matchAudio?.onOwnCast(info, this.predictor.visualX, this.predictor.visualY, target?.id ?? null);
      this.units.face(selfId, ax, ay, true);
      this.omaCasts.push({
        n,
        program: info.id,
        clip,
        castKind: castKindOf(st.shape.kind, st.aim),
        isDirectStrike: isDirect,
        isDash: false,
        useEst,
        shapes: r.shapes,
        color,
        look: info.look,
        ax,
        ay,
        startX: this.predictor.visualX,
        startY: this.predictor.visualY,
        targetId: target?.id ?? null,
        sentEstTick: est,
        appliesTick: null,
        damageTick: null,
        windupTicks,
        targetTick,
      });
      this.triggerSudoCast(selfId, info, stage, slot, this.predictor.visualX, this.predictor.visualY, ax, ay, target?.id ?? null, color, now, true, (targetTick - clkStart) / this.match.tickRate);
    } else if (isOmaDash && selfId !== undefined) {
      const windupTicks = this.ticks(info.castSeconds);
      const launchTick = omaDashLaunchRenderTick(est, null, windupTicks, this.match.windowTicks);
      this.castPred.begin(n, info, stage, { sx: this.predictor.x, sy: this.predictor.y, ax: cmd.x ?? this.predictor.x, ay: cmd.y ?? this.predictor.y, target, team: this.match.team }, est);
      this.units.retimeDash(selfId, Math.max(0.04, (launchTick - est) / this.match.tickRate), now / 1000);
      this.matchAudio?.onOwnCast(info, this.predictor.visualX, this.predictor.visualY, target?.id ?? null);
      this.units.face(selfId, ax, ay, true);
      this.omaCasts.push({
        n,
        program: info.id,
        clip: "dash",
        castKind: "move",
        isDirectStrike: false,
        isDash: true,
        useEst: true,
        shapes: r.shapes,
        color,
        look: info.look,
        ax,
        ay,
        startX: this.predictor.visualX,
        startY: this.predictor.visualY,
        targetId: null,
        sentEstTick: est,
        appliesTick: null,
        damageTick: null,
        windupTicks,
        targetTick: launchTick,
      });
      this.triggerSudoCast(selfId, info, stage, slot, this.predictor.visualX, this.predictor.visualY, ax, ay, null, color, now, true, Math.max(0.04, (launchTick - est) / this.match.tickRate));
      for (const s of r.shapes) if (s.main && !this.ownTelegraphPlain) this.holo.flash(s.shape, { color, look: info.look, opacity: 1 }, now);
    } else {
      this.castPred.begin(n, info, stage, { sx: this.predictor.x, sy: this.predictor.y, ax: cmd.x ?? this.predictor.x, ay: cmd.y ?? this.predictor.y, target, team: this.match.team }, est);
      // The own figure starts its cast clip in this frame; its cast marker lands when the wind-up ends.
      if (selfId !== undefined && !info.recall) {
        this.units.castStart(selfId, castClipFor(st.shape.kind, st.aim), info.castSeconds, true);
        this.matchAudio?.onOwnCast(info, this.predictor.visualX, this.predictor.visualY, target?.id ?? null);
        if (isDirect || st.shape.kind === "line") this.units.face(selfId, ax, ay, true);
        if (!isDirect) this.triggerFigureCastFx(selfId, castKindOf(st.shape.kind, st.aim), this.predictor.visualX, this.predictor.visualY, ax - this.predictor.visualX, ay - this.predictor.visualY, color, now / 1000);
        if (heroFxKitOf(this.figureIdOfEntity(selfId))) {
          this.triggerSudoCast(selfId, info, stage, slot, this.predictor.visualX, this.predictor.visualY, ax, ay, target?.id ?? null, color, now, true);
        }
      }
      // Confirmation in this frame: the shape flashes where it was aimed, the slot flashes, the Operative turns.
      for (const s of r.shapes) if (s.main && !isDirect && !this.ownTelegraphPlain) this.holo.flash(s.shape, { color, look: info.look, opacity: 1 }, now);
    }
    this.noteStageCast(info, stage, est);
    this.bar.flash(slot, now);
    if (cmd.x !== undefined && cmd.y !== undefined) this.predictor.face(target ? target.x : cmd.x, target ? target.y : cmd.y);
    // The release-to-confirmation measurement is the hand's.
    if (this.origin === "hand") this.pendingConfirm = t0;
    return n;
  }

  /**
   * The Uplink key: the Uplink every Operative holds where the match has one (its own slot on the bar), else the
   * build's Program that takes its owner home (uplink.ts). It casts at once, like a release: the same readiness
   * checks, prediction, channel and refusals as any Program.
   */
  private uplink(t0: number): void {
    const v = this.latest;
    if (!v || this.hud.ended) return;
    const c = uplinkChoice(this.book, v);
    if (c.info === null) {
      this.hud.toast(c.text);
      return;
    }
    if (!v.self.alive) {
      this.hud.toast("Offline");
      return;
    }
    if (this.aiming) this.cancelAim();
    this.castNow(c.innate ? ActionBar.UPLINK_SLOT : this.bar.slotOf(c.info.id), c.info, t0);
  }

  private slotClicked(slot: number): void {
    const info = this.programInSlot(slot);
    if (!info) return;
    this.castNow(slot, info, performance.now());
  }

  /** Why a slot cannot be cast right now, for the bar. */
  private slotStatus(id: string): SlotStatus {
    const charges = this.chargesOf(id);
    const v = this.latest;
    const info = v ? this.ownProgram(v, id) : null;
    if (!v || !info) return { lock: null, charges };
    const st = this.stageNow(id, info);
    const stage = st.stage > 0 ? { next: st.stage + 1, of: st.of, left: st.left / this.match.tickRate, total: st.total / this.match.tickRate } : null;
    const r0 = this.slotLock(id, info, v, charges, st.stage);
    const chargeWait = r0.lock === "noCharge" && id !== this.bar.uplinkId
      ? chargeWaitModel(info, v.self.programs.find((program) => program.id === id), v.self.effects, this.match.tickRate)
      : null;
    return { ...r0, stage, chargeWait };
  }

  private showChargeWait(id: string): boolean {
    const message = () => this.slotStatus(id).chargeWait?.message ?? "";
    if (!message()) return false;
    this.hud.toast(message);
    return true;
  }

  private slotLock(id: string, info: ProgramInfo, v: PlayerView, charges: number, stage: number): { lock: SlotLock; charges: number } {
    const input = this.aimInput(info) ?? {
      info,
      sx: v.self.x,
      sy: v.self.y,
      selfId: v.self.id,
      selfRadius: v.self.radius,
      myTeam: v.team,
      cx: v.self.x,
      cy: v.self.y,
      hovered: null,
      charges: this.chargesOf(id),
      bandwidth: v.self.bandwidth,
      energy: v.self.energy,
      integrity: v.self.integrity,
      credits: v.self.credits,
      disabled: v.self.disabled,
      rooted: v.self.rooted,
      busy: false,
      stage,
    };
    const r = readiness(input);
    if (r === "noCharge" || r === "noBandwidth" || r === "noEnergy" || r === "noIntegrity" || r === "noCredits" || r === "disabled" || r === "busy") return { lock: r, charges };
    if (r === "rooted") return { lock: "disabled", charges };
    // Out of range: a targeted Program while an enemy (or ally) under the cursor is beyond its reach (a cast now
    // walks into range first).
    const h = this.hovered;
    const st = info.stages[Math.min(stage, info.stages.length - 1)];
    if ((st.aim === "enemy" || st.aim === "ally") && h && (st.aim === "enemy") === (h.team !== v.team)) {
      const reach = st.castRange + h.radius;
      if (Math.hypot(h.x - this.predictor.x, h.y - this.predictor.y) > reach) return { lock: "outOfRange", charges };
    }
    return { lock: null, charges };
  }

  // -------------------------------------------------------------------------------------------------------------
  // Input

  private groundUnderMouse(w = this.width, h = this.height): { x: number; y: number } | null {
    const n = this.input.ndc(w, h);
    return this.rig.groundAt(n.x, n.y);
  }

  private pointerDown(button: number, t0: number): void {
    if (this.hud.ended || this.menu || this.shop.open) return;
    if (this.pickFrame) this.hovered = this.pick(this.pickFrame.view, this.pickFrame.states);
    // While a Program is aimed: the left button casts at once, the right button cancels (and does nothing else).
    if (this.aiming) {
      if (button === 0) this.releaseAim(t0);
      else this.cancelAim();
      return;
    }
    const p = this.groundUnderMouse();
    if (!p) return;
    if (button === 2 && this.shiftHeld && this.settings.attackMoveClick) {
      this.rightDrag = null;
      this.attackMoveClick(p, t0);
    } else if (button === 2) {
      this.aMode = false;
      const h = this.hovered;
      if (h && h.team !== this.match.team && h.attackable) {
        this.orderAttack(h, false, t0);
        this.rightDrag = null;
      } else if (h && h.kind === "structure") {
        // A shielded structure cannot be attacked yet: walk up to it, as in LoL, and say why.
        this.orderMove(p.x, p.y, true, t0);
        this.rightDrag = null;
        this.hud.toast("Target is invulnerable");
      } else {
        this.orderMove(p.x, p.y, true, t0);
        this.rightDrag = { lastX: p.x, lastY: p.y, at: performance.now() };
      }
    } else if (button === 0 && this.aMode) {
      this.attackMoveClick(p, t0);
    }
  }

  /**
   * The attack-move click (the left click after the attack-move key, or Shift + right click): onto an enemy it
   * attacks that enemy first, onto an own Drone it denies, on the ground it walks there and attacks on the way.
   */
  private attackMoveClick(p: { x: number; y: number }, t0: number): void {
    this.aMode = false;
    const h = this.hovered;
    if (h && h.team === this.match.team && h.kind === "drone") {
      // Deny: an explicit attack with allowOwn; the attack-move itself never takes an own Drone.
      this.orderAttack(h, true, t0);
    } else if (h && h.team !== this.match.team && h.attackable) {
      this.orderAttackMove(p.x, p.y, t0, h);
    } else {
      this.orderAttackMove(p.x, p.y, t0, null);
    }
  }

  private action(a: Action, down: boolean, t0 = performance.now()): void {
    if (a === "scoreboard") {
      this.hud.setScoreboard(down && !this.hud.ended);
      return;
    }
    if (a.startsWith("program")) {
      const slot = Number(a.slice(7)) - 1;
      if (down) {
        if (!this.hud.ended) this.beginAim(slot, t0);
      } else if (this.aiming && this.aiming.slot === slot) {
        this.releaseAim(t0);
      }
      return;
    }
    if (!down) return;
    switch (a) {
      case "attackMove":
        this.aMode = true;
        return;
      case "stop":
        this.aMode = false;
        this.rightDrag = null;
        this.orderStop();
        return;
      case "shop":
        if (this.shop.open || !this.menu) this.toggleShop();
        return;
      case "cameraLock":
        this.locked = !this.locked;
        this.hud.toast(this.locked ? "Camera locked" : "Camera free");
        return;
      case "menu":
        if (this.shop.open) this.toggleShop(false);
        else if (this.aiming) this.cancelAim();
        else if (this.castQueue.current) this.cancelQueuedCast(null);
        else if (this.aMode) this.aMode = false;
        else if (this.hud.closeHelp()) this.hud.syncTransients();
        else if (!this.scripts?.dismissPanel() && !this.recap.dismiss()) this.toggleMenu();
        return;
      case "uplink":
        this.uplink(t0);
        return;
      case "pauseScripts":
        // Master pause: the script is not run and sends nothing until the key is pressed again.
        this.scripts?.togglePause();
        return;
      default:
        return;
    }
  }

  private toggleShop(open?: boolean): void {
    this.shop.toggle(open);
    this.hud.syncTransients();
    this.input.sync();
  }

  private toggleMenu(): void {
    if (this.menu) {
      this.menu.remove();
      this.menu = null;
      this.hud.syncTransients();
      this.input.sync();
      return;
    }
    this.menu = settingsMenu(this.settings, this.keys, {
      applyAudio: (settings) => this.audio?.apply(settings),
      previewAnnouncer: (voice) => this.audio?.previewAnnouncer(voice),
      inputChanged: () => this.input.sync(),
      graphics: { tier: this.worldDetail, frame: () => this.frameMeter.figure() },
      fullscreen: () => {
        this.toggleMenu();
        void this.input.fullscreen();
      },
      leave: () => {
        this.net.send({ t: "leave" });
        this.opts.onLeave();
      },
      close: () => this.toggleMenu(),
    }, this.scripts?.keys ?? null);
    this.hud.mountMenu(this.menu);
    this.hud.syncTransients();
    this.input.sync();
  }

  // -------------------------------------------------------------------------------------------------------------
  // Frame

  /** Where a unit a script drew on stands in this frame: the own Operative where it is drawn, others as last drawn. */
  private scriptBody(id: number, view: PlayerView, self: { x: number; y: number } | null): OverlayBody | null {
    if (id === view.self.id) return self ? { x: self.x, y: self.y, radius: view.self.radius } : null;
    const p = this.hidden.has(id) ? undefined : this.lastPos.get(id);
    if (p) return { x: p.x, y: p.y, radius: p.radius };
    const s = view.structures.find((x) => x.id === id && x.visible && x.status === "up");
    return s ? { x: s.x, y: s.y, radius: s.radius } : null;
  }

  private lookup = (id: number): TargetInfo | null => {
    const v = this.latest;
    if (!v) return null;
    const e = v.entities.find((x) => x.id === id);
    if (e) return { x: e.x, y: e.y, radius: e.radius };
    const s = v.structures.find((x) => x.id === id && x.status === "up" && x.visible);
    return s ? { x: s.x, y: s.y, radius: s.radius } : null;
  };

  private drawDirectStrikes(tick: number): void {
    for (const { ev, tracer, tick: arrival } of this.queue) {
      if (!tracer || tick < tracer.start || ev.type !== "damage" || ev.attacker === null) continue;
      const source = this.lastPos.get(ev.attacker), victim = this.lastPos.get(ev.target);
      if (!source || !victim) continue;
      if (!tracer.origin) {
        if (ev.attacker === this.latest?.self.id) this.units.face(ev.attacker, victim.x, victim.y, true);
        const figId = this.figureIdOfEntity(ev.attacker);
        this.muzzleOfOperative(ev.attacker, figId, source.x, source.y,
          victim.x-source.x, victim.y-source.y, this.fxTmp);
        tracer.origin = { x: this.fxTmp.x, h: this.fxTmp.y, y: this.fxTmp.z };
      }
      const origin = tracer.origin;
      const dx = victim.x-origin.x, dy = victim.y-origin.y;
      const length = Math.hypot(dx,dy) || 1;
      const isOmaStrike = this.figureIdOfEntity(ev.attacker) === "oma";
      const reach = isOmaStrike ? Math.max(0.32, length - victim.radius * 0.65) : Math.max(0, length - victim.radius * 0.84);
      const progress = Math.min(1, (tick-tracer.start)/Math.max(0.001, arrival-tracer.start));
      const distance = reach*progress;
      const streakLen = isOmaStrike ? Math.max(0.35, Math.min(distance, 1.65)) : Math.min(distance, 1.65);
      this.vfx.castStreak(origin.x + dx/length*distance, origin.h + (1.16-origin.h)*progress,
        origin.y + dy/length*distance, dx/length, dy/length, streakLen, TEAM_COLOR[source.team]);
    }
  }

  private processEvents(renderTick: number, myTeam: TeamName, selfId: number): void {
    let i = 0;
    const now = performance.now();
    while (i < this.queue.length && this.queue[i].tick <= renderTick) {
      const { ev, creditAt, droneRewardShown, predicted, sent, predictedCast } = this.queue[i];
      i++;
      // After a pause without frames (background tab) old events are dropped instead of replayed in one burst;
      // deaths still hide their units.
      if (ev.tick < renderTick - 30) {
        if (ev.type === "death") this.hidden.add(ev.entity);
        continue;
      }
      this.matchAudio?.onEvent(ev, selfId, myTeam, predicted === true || predictedCast === true);
      switch (ev.type) {
        case "castEnded": {
          this.castPred.castEnded(ev.program, this.timeline.now(now), now);
          if (this.omaCasts.length > 0) this.omaCasts = this.omaCasts.filter((oc) => oc.program !== ev.program);
          if (this.latest && this.ownProgram(this.latest, ev.program)?.recall) {
            this.ownUplinkBroken = true;
            this.ownUplinkCutTick = ev.tick;
          }
          if (ev.reason !== "rebuilt") this.hud.toast(`${ev.program}: ${ev.reason === "targetGone" ? "target gone" : ev.reason}`);
          break;
        }
        case "respawn":
          // The own figure got up when the view brought it back (onView); the late event would start it again.
          if (ev.entity !== selfId) {
            this.units.respawn(ev.entity);
            const e = this.latest?.entities.find((x) => x.id === ev.entity);
            if (e) {
              if (!heroKitReplaces(this.figureIdOfEntity(ev.entity), "respawnColumn")) this.vfx.respawn(e.x, e.y, TEAM_COLOR[e.team]);
              {
                this.sudoFx.onRespawn(this.figureIdOfEntity(ev.entity), now / 1000, e.x, e.y, TEAM_COLOR[e.team]);
              }
            }
          }
          break;
        case "damage": {
          const p = this.lastPos.get(ev.target);
          if (!p) break;
          if (ev.attacker === selfId && ev.program) this.castPred.contact(ev.program, ev.target);
          const source = ev.attacker === null ? undefined : this.lastPos.get(ev.attacker);
          const shape = ev.program ? this.infoOf(this.seatOf(ev.attacker), ev.program)?.shape.kind : undefined;
          const flight = ev.attacker === selfId ? this.attackPred.shots.find(s => s.target === ev.target && s.hitTick === ev.tick) : undefined;
          if (source?.subtype === "wrecker" && ev.attacker !== null && (ev.sourceKind === "neutral" || ev.sourceKind === "drone")) {
            this.units.slam(ev.attacker, now / 1000);
          }
          let displayed = ev.amount;
          if (ev.target === selfId) {
            const bracket = this.timeline.at(ev.tick - 0.01);
            if (bracket?.b) {
              const { a, b } = bracket;
              const hp = (tick: number) => contactIntegrity(a.self.integrity, b.self.integrity, selfId, b.events, tick);
              displayed = meterLoss(hp(ev.tick - 1), hp(ev.tick), ev.amount);
            }
          }
          this.combat.damage(ev, p, source, selfId, shape, flight, now, this.rig, displayed);
          if (source && ev.sourceKind === "basicAttack" && ev.attacker !== null) {
            const figure = this.figureIdOfEntity(ev.attacker);
            if (figure && !heroKitReplaces(figure, "basicImpact")) this.figureFx.observeBasicDamage(now/1000, ev.tick, ev.attacker, figure, TEAM_COLOR[source.team], ev.target, p.x, 1.15, p.y);
            if (heroFxKitOf(figure)) {
              const dx = flight ? flight.dx : p.x - source.x;
              const dy = flight ? flight.dy : p.y - source.y;
              const dist = Math.hypot(p.x - source.x, p.y - source.y);
              const isMelee = Boolean(flight?.hideBolt) || dist - source.radius - p.radius <= 1.35;
              const combo = this.units.figureOf(ev.attacker)?.director.lastAttackVariant ?? 0;
              const hitH = p.kind === "structure" ? 2.4 : p.kind === "operative" ? 1.15 : Math.max(0.55, p.radius * 0.9);
              this.sudoFx.onBasicHit(figure, now / 1000, ev.target, p.x, hitH, p.y, dx, dy, TEAM_COLOR[source.team], combo, isMelee, source.x, source.y);
              if (ev.attacker === selfId && this.settings.screenShake && !this.combat.reduced) {
                this.rig.kick(now, dx, dy, isMelee ? 4.6 : combo % 3 === 2 ? 4.2 : 2.4, 95, 60);
              }
            }
          } else if (source && ev.sourceKind === "program" && ev.attacker !== null && heroFxKitOf(this.figureIdOfEntity(ev.attacker))) {
            const dx = p.x - source.x;
            const dy = p.y - source.y;
            const info = ev.program ? this.infoOf(this.seatOf(ev.attacker), ev.program) : null;
            const isUlt = Boolean(
              ev.program && (this.sudoUltimatePrograms.has(ev.program) || ev.program === "pulse" || ev.program === "timestop" || ev.program === "refresh" || info?.shape.kind === "nova"),
            );
            const hitH = p.kind === "structure" ? 2.4 : p.kind === "operative" ? 1.15 : Math.max(0.55, p.radius * 0.9);
            this.sudoFx.onProgramHit(this.figureIdOfEntity(ev.attacker), now / 1000, ev.target, p.x, hitH, p.y, dx, dy, TEAM_COLOR[source.team], shape, isUlt);
            if (ev.attacker === selfId && this.settings.screenShake && !this.combat.reduced) {
              this.rig.kick(now, dx, dy, isUlt ? 6.0 : 4.2, isUlt ? 145 : 110, 90);
            }
          }
          if (heroFxKitOf(this.figureIdOfEntity(ev.target))) {
            const dx = source ? p.x - source.x : 1;
            const dy = source ? p.y - source.y : 0;
            const heavy = ev.amount >= p.maxIntegrity * 0.08;
            this.sudoFx.onTakeHit(this.figureIdOfEntity(ev.target), now / 1000, ev.target, p.x, 1.12, p.y, dx, dy, TEAM_COLOR[source?.team ?? "N"], heavy);
            if (ev.target === selfId && heavy && this.settings.screenShake && !this.combat.reduced) {
              this.rig.kick(now, dx, dy, 3.0, 95, 160);
            }
          }
          break;
        }
        case "heal": {
          const p = this.lastPos.get(ev.target);
          if (p) this.combat.heal(p, ev.target, ev.amount, selfId, now, ev.source);
          break;
        }
        case "cast": {
          // An own cast the prediction shows already has its wind-up on screen.
          if (!predictedCast) this.fx.onCast(ev);
          if (!predictedCast) this.castClip(ev);
          if (sent && !sent.drawn) {
            sent.drawn = true;
            this.stats.castReleaseToDrawn.push(now - sent.at);
          }
          const a = this.lastPos.get(ev.caster);
          if (a && ev.caster !== selfId) this.units.face(ev.caster, ev.x, ev.y);
          break;
        }
        case "lastHit": {
          if (ev.target === null) break;
          const target = this.lastPos.get(ev.target);
          if (droneRewardShown !== undefined) {
            if (target) {
              if (!droneRewardShown) this.effects.queueDroneReward(ev.credits, target);
              this.vfx.credits(target.x, target.y);
            }
            break;
          }
          const p = target ?? this.lastPos.get(selfId);
          if (p) {
            if (ev.denied) this.effects.text(p.x, p.y, 1.6, "denied", "denied", 900);
            else {
              this.effects.credits(p.x, p.y, ev.credits, "lastHit");
              this.vfx.credits(p.x, p.y);
            }
          }
          break;
        }
        case "attack": {
          const a = this.lastPos.get(ev.attacker);
          const t = ev.target !== null ? this.lastPos.get(ev.target) : undefined;
          if (ev.attacker === selfId && this.attackClick && this.attackClick.target === ev.target) {
            this.stats.attackClickToServerShot.push(now - this.attackClick.at);
            this.attackClick = null;
          }
          // An own attack the prediction already showed is not shown a second time.
          if (predicted) break;
          if (a && t) this.units.face(ev.attacker, t.x, t.y, ev.attacker === selfId);
          this.units.attackStart(ev.attacker, ev.target);
          this.structures.attackAnim(ev.attacker);
          if (a) this.releases.push(ev);
          break;
        }
        case "death": {
          const p = this.lastPos.get(ev.entity);
          this.hidden.add(ev.entity);
          if (p) {
            const color = TEAM_COLOR[(p.team as "A" | "B" | "N") ?? "N"];
            if (ev.entity === selfId) break;
            if (this.isOperative(ev.entity)) {
              this.operativeDown(ev.entity, p.x, p.y, color, now);
              break;
            }
            if (p.subtype === "wrecker") this.vfx.objective("wrecker", p.x, p.y, color, p.radius, this.combat.reduced);
            else if (p.kind !== "structure") this.vfx.unitDeath(p.x, p.y, color, p.radius);
          }
          this.units.kill(ev.entity);
          break;
        }
        case "credits": {
          if (creditAt === undefined) break;
          const position = typeof creditAt === "number" ? this.lastPos.get(creditAt) : creditAt;
          const p = position ?? this.lastPos.get(selfId);
          if (p) this.effects.credits(p.x, p.y, ev.amount, ev.reason === "kill" || ev.reason === "assist" ? "elimination" : ev.reason === "wrecker" ? "wrecker" : "other");
          break;
        }
        case "kill": {
          this.hud.kill(ev, myTeam);
          this.matchAudio?.onKill(ev, myTeam);
          const me = this.match.seat;
          if (ev.victimSeat === me) this.killer = ev.killerSeat >= 0 ? (this.match.roster[ev.killerSeat]?.name ?? null) : "the defenses";
          if (ev.killerSeat >= 0 && heroFxKitOf(this.match.roster[ev.killerSeat]?.figure)) {
            const victimId = this.latest?.players[ev.victimSeat]?.entityId ?? -1;
            const vp = victimId >= 0 ? this.lastPos.get(victimId) : undefined;
            const kTeam = this.match.roster[ev.killerSeat]?.team ?? myTeam;
            if (vp) this.sudoFx.onKill(this.match.roster[ev.killerSeat]?.figure ?? null, now / 1000, vp.x, vp.y, TEAM_COLOR[kTeam]);
            if (ev.killerSeat === me && this.settings.screenShake && !this.combat.reduced) {
              this.rig.kick(now, 0.25, 0.96, 5.4, 150, 0);
            }
          }
          break;
        }
        case "structure": {
          const s = this.latest?.structures.find((x) => x.id === ev.structure);
          if (s) {
            // The public announcement is independent of the effect the team can see.
            if (s.visible || this.fog.at(s.x, s.y) > 0.5) {
              const color = TEAM_COLOR[s.team];
              if (ev.change === "destroyed") this.vfx.objective(s.kind === "core" ? "core" : "node", s.x, s.y, color, s.radius, this.combat.reduced);
              else if (ev.change === "down") this.vfx.objective("gate", s.x, s.y, color, s.radius, this.combat.reduced);
              else this.vfx.structureOnline(s.x, s.y, color, s.radius);
            }
          }
          break;
        }
        case "pickup": {
          const p = this.lastPos.get(ev.entity);
          if (p && ev.implemented) this.vfx.pickup(p.x, p.y);
          if (!ev.implemented) this.hud.toast(`${ev.buff} picked up (no effect yet)`);
          else if (ev.entity === selfId && ev.ticks !== undefined) this.hud.toast(`${ev.buff} for ${Math.round(ev.ticks / this.match.tickRate)} s`);
          break;
        }
        case "objective":
          if (ev.change === "captured" && ev.team) {
            const relay = this.latest?.objectives?.find(o => o.type === "relay");
            if (relay) this.vfx.objective("relay", relay.x, relay.y, TEAM_COLOR[ev.team], relay.radius, this.combat.reduced);
          }
          for (const a of announcementsOf([ev], myTeam, this.match.map)) this.announceObjective(a, ev.tick);
          break;
        default:
          break;
      }
    }
    if (i > 0) this.queue.splice(0, i);
  }

  private pick(view: PlayerView, states: EntityState[], w = this.width, h = this.height): Pickable | null {
    const n = this.input.ndc(w, h);
    if (!this.input.inside || !view.self.alive) return null;
    this.rig.groundAt(n.x, n.y);
    const ray = this.rig.ray;
    const candidates: Pickable[] = [];
    for (const s of states) {
      const e = s.e;
      if (e.kind === "projectile" || e.kind === "pickup" || e.inert || this.hidden.has(e.id)) continue;
      // Own units are pickable only for a deny (A on an own Drone) and while an ally-targeted Program is aimed.
      const allyAim = this.aiming !== null && this.aiming.info.aim === "ally";
      if (e.team === view.team && !(this.aMode && e.kind === "drone") && !allyAim) continue;
      candidates.push({ ...this.pickableOf(e, view.team), x: s.x, y: s.y });
    }
    for (const s of view.structures) if (s.team !== view.team && s.status === "up") candidates.push(this.pickableOfStructure(s));
    let best: Pickable | null = null;
    let bestScore = Infinity;
    const o = ray.origin;
    const d = ray.direction;
    for (const c of candidates) {
      const tol = c.kind === "structure" ? 0.2 : 0.35;
      let dist = Infinity;
      for (let k = 0; k <= 4; k++) {
        const h = (c.height * k) / 4;
        const t = (h - o.y) / d.y;
        const px = o.x + d.x * t;
        const pz = o.z + d.z * t;
        dist = Math.min(dist, Math.hypot(px - c.x, pz - c.y));
      }
      if (dist > c.radius + tol) continue;
      const score = dist / (c.radius + tol) - (c.kind === "operative" ? 0.15 : 0);
      if (score < bestScore) {
        best = c;
        bestScore = score;
      }
    }
    return best;
  }

  private setLastPos(id: number, x: number, y: number, radius: number, team: CombatBody["team"], kind: string, subtype: string, maxIntegrity: number): void {
    const existing = this.lastPos.get(id);
    if (existing) {
      existing.x = x; existing.y = y; existing.radius = radius; existing.team = team;
      existing.kind = kind; existing.subtype = subtype; existing.maxIntegrity = maxIntegrity;
    } else {
      this.lastPos.set(id, { x, y, radius, team, kind, subtype, maxIntegrity });
    }
  }

  private readonly onVisibility = (): void => {
    if (this.disposed) return;
    if (document.hidden) {
      if (this.raf) {
        cancelAnimationFrame(this.raf);
        this.raf = 0;
      }
    } else if (!this.raf) {
      this.lastFrame = 0;
      this.raf = requestAnimationFrame(this.frame);
    }
  };

  private readonly frame = (now: number): void => {
    if (this.disposed) return;
    if (document.hidden) {
      this.raf = 0;
      return;
    }
    this.raf = requestAnimationFrame(this.frame);
    if (!this.drawing) return;
    if (!this.live && performance.now() >= this.goAt) this.goLive();
    this.input.sync();
    this.input.drawCaptureHint(this.aiming !== null);
    this.frameMeter.tick(now);
    const frameStart = performance.now();
    const dtMs = this.lastFrame ? Math.min(100, now - this.lastFrame) : 16;
    this.lastFrame = now;
    const seconds = dtMs / 1000;
    const view = this.latest;
    // Read once and handed on: the canvas keeps its size within a frame, and asking for it after the frame's DOM
    // writes (name plates, bars) made the browser lay out the page again for every Operative.
    const w = this.width;
    const h = this.height;
    // Marks in the world (name plates, numbers, glyphs, labels) keep their size against the units: the factor
    // follows the zoom and the height of the view (world.css, --ws).
    const ws = Math.max(0.7, Math.min(1.5, (CAMERA.zoomDefault / this.rig.distance) * Math.max(0.8, Math.min(1.5, h / 900))));
    if (Math.abs(ws - this.worldScale) > 0.01) {
      this.worldScale = ws;
      this.overlay.style.setProperty("--ws", ws.toFixed(2));
    }

    if (view) {
      const est = this.timeline.now(frameStart);
      const renderTick = est - this.timeline.delay;
      this.renderTick = renderTick;
      if (!view.self.alive) this.conceal.reset();
      const ownConcealed = view.self.alive && this.conceal.hidden(view.self.hidden, est);
      this.units.selfConcealed = ownConcealed;
      if (this.worldDirty) this.updateWorld();
      // The own wind-up or channel holds the Operative (no walking, no attacks) in the prediction as in the core.
      const busy = this.castPred.busyUntil();
      this.predictor.holdUntil = busy;
      this.attackPred.holdUntil = busy;
      this.predictor.swing = this.attackPred.swing;
      this.flushHeld();
      this.updateQueuedCast(est, frameStart);
      this.predictor.update(est, dtMs, this.lookup);
      const ip = this.timeline.at(renderTick);
      const sample = ip ? (ip.f > 0.5 && ip.b ? ip.b : ip.a) : view;
      this.contactViews.advance(renderTick, frameStart, v => this.hud.observe(v));
      const presented = this.contactViews.current ?? sample;
      const timelineHp = ip?.b ? contactIntegrity(ip.a.self.integrity, ip.b.self.integrity, view.self.id, ip.b.events, renderTick)
        : (ip?.a.self.integrity ?? presented.self.integrity);
      const shown = sample.structures === presented.structures ? sample : { ...sample, structures: presented.structures };
      const states = ip ? interpolate(ip) : [];
      this.statesNow.clear();
      for (const s of states) {
        this.setLastPos(s.e.id, s.x, s.y, s.e.radius, s.e.team, s.e.kind, s.e.subtype, s.e.maxIntegrity);
        this.statesNow.set(s.e.id, s);
      }
      for (const s of view.structures) this.setLastPos(s.id, s.x, s.y, s.radius, s.team, "structure", s.kind, s.maxIntegrity);
      const selfPosition = this.lastPos.get(view.self.id);
      if (selfPosition && view.self.alive) {
        selfPosition.x = this.predictor.visualX;
        selfPosition.y = this.predictor.visualY;
      }
      waitForDashContact(this.queue, renderTick, this.lastPos);
      const ownHp = Math.min(view.self.maxIntegrity, timelineHp + pendingDamage(this.queue, view.self.id, renderTick));
      for (const { ev, tick } of this.queue) {
        if (tick > renderTick + 0.3 * this.match.tickRate) break;
        if (ev.type === "attack") {
          const source = this.units.visuals.get(ev.attacker);
          if (source?.e.subtype === "wrecker") {
            const lead = Math.max(0, (tick - renderTick) / this.match.tickRate) + 0.15;
            source.um?.anim.prepareSlam(now / 1000, lead);
          }
        } else if (ev.type === "damage" && ev.attacker !== null && (ev.sourceKind === "neutral" || ev.sourceKind === "drone")) {
          const source = this.units.visuals.get(ev.attacker);
          if (source?.e.subtype === "wrecker") source.um?.anim.approachSlam(now / 1000, (tick - renderTick) / this.match.tickRate);
        }
      }
      this.drawDirectStrikes(renderTick);
      this.processEvents(renderTick, view.team, view.self.id);
      // The own Operative is drawn where the prediction says, everything else at render time.
      const draw: UnitDrawInfo[] = [];
      const present = new Set<number>();
      for (const s of states) {
        present.add(s.e.id);
        if (this.hidden.has(s.e.id)) continue;
        if (s.e.id === view.self.id) continue;
        // Program shots are holograms (programFx); an own basic shot that a predicted one stands for is not drawn twice.
        if (s.e.kind === "projectile") {
          if ((s.e.sourceId !== null && this.lastPos.get(s.e.sourceId)?.subtype === "wrecker") || s.e.subtype !== "basic" || (s.e.sourceId === view.self.id && this.attackPred.covers(s.e.targetId, s.e.id))) continue;
          const flight = this.shotContacts.sample(s, ip?.b ?? null, renderTick);
          if (flight) {
            const target = s.e.targetId === null ? undefined : this.lastPos.get(s.e.targetId);
            const amplified = s.e.sourceId === view.self.id && !!target && view.self.attackDamage >= target.maxIntegrity * 0.15;
            draw.push(amplified ? { ...flight, amplified } : flight);
          }
          continue;
        }
        // Pickups are the kit's tokens (objectiveLayer.ts) once those are loaded.
        if (s.e.kind === "pickup" && !this.graybox && this.world && this.objectiveLayer.canDraw(s.e.subtype)) continue;
        const delayed = pendingDamage(this.queue, s.e.id, renderTick);
        draw.push(delayed ? { ...s, e: { ...s.e, integrity: Math.min(s.e.maxIntegrity, s.e.integrity + delayed) } } : s);
      }
      for (const id of this.hidden) if (!present.has(id)) this.hidden.delete(id);
      // The Relay's mast stands in its holder's colour also where the team does not see it: the map and its holder
      // are public (the view lists the mast only while it is seen).
      const relay = shown.objectives?.find((o) => o.type === "relay");
      if (relay && !present.has(relay.entityId)) {
        const team = relay.owner ?? "N";
        draw.push({ e: { ...RELAY_STANDIN, id: relay.entityId, team, x: relay.x, y: relay.y, radius: relay.radius }, x: relay.x, y: relay.y, dx: 0, dy: 0 });
        this.setLastPos(relay.entityId, relay.x, relay.y, relay.radius, team, "neutral", "relay", 1);
      }
      // BITE: the basic shots of every seen holder carry its burn.
      this.units.biteSources.clear();
      for (const e of shown.entities) if (e.kind === "operative" && e.buffs.some((b) => b.name === "BITE")) this.units.biteSources.add(e.id);
      if (view.self.buffs.some((b) => b.name === "BITE")) this.units.biteSources.add(view.self.id);
      this.attackPred.burning = this.units.biteSources.has(view.self.id);
      if (view.self.alive) {
        const selfEntity = view.entities.find((e) => e.id === view.self.id);
        if (selfEntity) {
          const sx = this.predictor.visualX;
          const sy = this.predictor.visualY;
          draw.push({ e: { ...selfEntity, integrity: ownHp }, x: sx, y: sy, dx: this.predictor.facingX, dy: this.predictor.facingY });
          this.setLastPos(view.self.id, sx, sy, selfEntity.radius, view.team, "operative", selfEntity.subtype, view.self.maxIntegrity);
        }
      }
      this.projScreen.multiplyMatrices(this.rig.camera.projectionMatrix, this.rig.camera.matrixWorldInverse);
      this.frustum.setFromProjectionMatrix(this.projScreen);
      this.units.figureNear = this.rig.distance < LOD_NEAR_DISTANCE;
      this.units.fieldNear = this.rig.distance <= CAMERA.zoomDefault;
      const attackPredState = { x: this.predictor.visualX, y: this.predictor.visualY, mode: this.predictor.mode, target: this.predictor.target, range: this.predictor.range, coreX: this.predictor.x, coreY: this.predictor.y };
      const attackTargetAt = (id: number) => {
        const p = this.lastPos.get(id);
        if (!p || this.hidden.has(id)) return null;
        if (!this.statesNow.has(id) && !view.structures.some(st => st.id === id && st.visible && st.status === "up")) return null;
        const height = p.radius > 1 ? 2.2 : this.isOperative(id) ? 1.15 : 0.6;
        // Where the core has it (vfxAttackFlight.ts, surelyInRange): its place in the newest view and how far it
        // can have walked in the ticks since.
        const known = view.entities.find(e => e.id === id);
        if (!known) return { ...p, height };
        return { ...p, height, serverX: known.x, serverY: known.y, drift: (known.moveSpeed / this.match.tickRate) * Math.max(0, est - view.tick) };
      };
      const nowSec = now / 1000;
      // The server stops at the deciding view; predicting on would release the own attack (and its sound) forever.
      const fighting = stillFighting(view.self.alive, view.winner);
      const newFlight = this.attackPred.update(frameStart, est, attackPredState, attackTargetAt, fighting, renderTick);
      // The predicted shot leaves now: the core keeps the figure visible from the release (concealment).
      if (newFlight) this.conceal.acted(est, this.revealTicks);
      const director = this.units.figureOf(view.self.id)?.director;
      const selfFigId = this.units.figureIdOf(view.self.id);
      const attackSync = basicAttackSyncFor(selfFigId);
      const isOma = selfFigId === "oma";
      const cancelAttackPrep = () => {
        this.units.cancelPrepAttack(view.self.id);
        if (this.attackPrepTrail) {
          this.attackPrepTrail.active = false;
          this.attackPrepTrail = null;
        }
      };
      const ensurePrepWhipTrail = (target: number | null, melee: boolean, releaseIn: number) => {
        const trailCfg = prepTrailFor(attackSync, melee);
        if (!trailCfg || !selfFigId || this.attackPrepTrail?.active) return;
        const t = target !== null ? this.lastPos.get(target) : null;
        const dx = (t?.x ?? attackPredState.x) - attackPredState.x;
        const dy = (t?.y ?? attackPredState.y) - attackPredState.y;
        const combo = director?.lastAttackVariant ?? 0;
        const initPos = trailCfg.seedBone && this.units.boneWorld(view.self.id, trailCfg.seedBone, this.fxTmp)
          ? {
              x: this.fxTmp.x,
              h: trailCfg.maxSampleHeight !== null ? Math.min(trailCfg.maxSampleHeight, this.fxTmp.y) : this.fxTmp.y,
              y: this.fxTmp.z,
            }
          : null;
        this.attackPrepTrail = this.figureFx.startAttackTrail(
          nowSec,
          view.self.id,
          selfFigId,
          melee ? "melee" : "ranged",
          TEAM_COLOR[view.team],
          attackPredState.x,
          attackPredState.y,
          dx,
          dy,
          initPos,
          combo,
        );
        if (melee) this.sudoFx.onBasicMeleeWindup(selfFigId, nowSec, view.self.id, dx, dy, releaseIn);
        this.sudoFx.onBasicWindupStart(selfFigId, nowSec, view.self.id, melee, attackPredState.x, attackPredState.y, dx, dy, TEAM_COLOR[view.team], combo, releaseIn);
      };
      const pulseHeavyCharge = (body: { x: number; y: number; maxIntegrity: number }, progress: number) => {
        if (view.self.attackDamage < body.maxIntegrity * 0.15 || this.combat.reduced) return;
        this.muzzleOfOperative(
          view.self.id,
          this.figureIdOfEntity(view.self.id),
          this.predictor.visualX,
          this.predictor.visualY,
          body.x - this.predictor.visualX,
          body.y - this.predictor.visualY,
          this.fxTmp,
        );
        this.vfx.chargePulse(this.fxTmp.x, this.fxTmp.y, this.fxTmp.z, TEAM_COLOR[view.team], 1.35, Math.max(0, Math.min(1, progress)));
      };
      let fired = newFlight;
      let firedFlight: PredictedShot | null = newFlight ? (this.attackPred.shots[this.attackPred.shots.length - 1] ?? null) : null;
      let firedMeleeOverride: boolean | null = null;
      if (attackSync) {
        if (view.self.attackReadyIn > 0) this.attackServerReadyTick = view.tick + view.self.attackReadyIn;
        const projSpeed = this.match.balance.operative.attack.projectileSpeed;
        if (newFlight && firedFlight) {
          const targetBody = attackTargetAt(firedFlight.target) ?? this.lastPos.get(firedFlight.target) ?? null;
          const dist = targetBody ? Math.hypot(targetBody.x - attackPredState.x, targetBody.y - attackPredState.y) : 0;
          const melee = targetBody !== null && dist - view.self.radius - targetBody.radius <= 1.2;
          const syncThis = melee ? attackSync.syncMelee : attackSync.syncRanged;
          if (syncThis) {
            const travelTicks = targetBody ? basicAttackTravelTicks(dist, targetBody.radius, projSpeed, this.match.tickRate) : 1;
            if (attackSync.syncedArrival) firedFlight.syncedArrival = true;
            if (melee) firedFlight.hideBolt = true;
            const autoRepeat = view.self.targetId === firedFlight.target;
            const serverReadyTick = this.attackServerReadyTick;
            const targetRenderTick = sudoTargetRenderTick({
              melee,
              firedTick: firedFlight.firedTick,
              launchTick: firedFlight.launchTick,
              hitTick: firedFlight.hitTick,
              autoRepeat,
              windowTicks: this.match.windowTicks,
              travelTicks,
              serverReadyTick,
            });
            firedFlight.estimateHit = melee ? targetRenderTick : targetRenderTick + travelTicks;
            const timeLeft = (targetRenderTick - renderTick) / this.match.tickRate;
            if (timeLeft > attackSync.releaseEps) {
              firedFlight.awaitingMuzzle = true;
              this.attackRelease = { flight: firedFlight, melee, autoRepeat, travelTicks, targetRenderTick, serverReadyTick };
              fired = false;
              firedFlight = null;
            } else {
              firedMeleeOverride = melee;
            }
          }
        }
        const pending = this.attackRelease;
        if (pending) {
          if (pending.flight.withdrawn !== null || !fighting) {
            cancelAttackPrep();
            this.attackRelease = null;
          } else {
            const targetBody = attackTargetAt(pending.flight.target) ?? this.lastPos.get(pending.flight.target) ?? null;
            const curTravelTicks = targetBody
              ? basicAttackTravelTicks(
                Math.hypot(targetBody.x - attackPredState.x, targetBody.y - attackPredState.y),
                targetBody.radius,
                projSpeed,
                this.match.tickRate,
              )
              : pending.travelTicks;
            const targetRenderTick = sudoTargetRenderTick({
              melee: pending.melee,
              firedTick: pending.flight.firedTick,
              launchTick: pending.flight.launchTick,
              hitTick: pending.flight.hitTick,
              autoRepeat: pending.autoRepeat,
              windowTicks: this.match.windowTicks,
              travelTicks: curTravelTicks,
              serverReadyTick: pending.serverReadyTick,
            });
            pending.travelTicks = curTravelTicks;
            pending.targetRenderTick = targetRenderTick;
            if (!pending.melee) pending.flight.estimateHit = targetRenderTick + curTravelTicks;
            const timeLeft = (targetRenderTick - renderTick) / this.match.tickRate;
            const shouldFire = pending.melee
              ? ((pending.flight.hitTick !== null && renderTick >= pending.flight.hitTick)
                || (pending.flight.hitTick === null && timeLeft <= attackSync.releaseEps))
              : (timeLeft <= attackSync.releaseEps || (pending.flight.hitTick !== null && renderTick + 1 >= pending.flight.hitTick));
            if (shouldFire) {
              pending.flight.awaitingMuzzle = false;
              fired = true;
              firedFlight = pending.flight;
              firedMeleeOverride = pending.melee;
              this.attackRelease = null;
            } else if (!this.attackPred.shots.includes(pending.flight)) {
              cancelAttackPrep();
              this.attackRelease = null;
            } else {
              const windupLead = pending.melee ? attackSync.windupLeadMelee : attackSync.windupLeadRanged;
              if (timeLeft <= windupLead) {
                const clip: AttackClip = pending.melee ? "attack_melee" : "attack_ranged";
                if (targetBody) this.units.face(view.self.id, targetBody.x, targetBody.y, false);
                this.units.retimePrepAttack(view.self.id, pending.flight.target, timeLeft, nowSec, clip);
                this.sudoFx.onBasicWindupFrame(selfFigId, nowSec, view.self.id, pending.melee, timeLeft);
                const trailCfg = prepTrailFor(attackSync, pending.melee);
                if (trailCfg && timeLeft <= trailCfg.lead && director?.preparedAttackMarker != null) {
                  ensurePrepWhipTrail(pending.flight.target, pending.melee, timeLeft);
                }
                if (targetBody) pulseHeavyCharge(targetBody, 1 - timeLeft / windupLead);
              }
            }
          }
        }
      }
      const firingTarget = fired ? (firedFlight?.target ?? this.attackPred.shots[this.attackPred.shots.length - 1]?.target ?? null) : null;
      if (fired) {
        const target = firingTarget === null ? null : attackTargetAt(firingTarget);
        if (target) this.units.face(view.self.id, target.x, target.y, true);
        if (firedMeleeOverride !== null) {
          const clip: AttackClip = firedMeleeOverride ? "attack_melee" : "attack_ranged";
          this.units.attackStart(view.self.id, firingTarget, true, nowSec, clip);
        } else {
          this.units.attackStart(view.self.id, firingTarget, true);
        }
      } else if (attackSync && !this.attackRelease) {
        const readyIn = this.attackPred.nextReadySeconds(est, attackPredState, attackTargetAt, view.self.alive);
        const target = attackSync.fallbackViewTarget ? (this.predictor.target ?? view.self.targetId) : this.predictor.target;
        const body = target === null ? undefined : this.lastPos.get(target);
        const dist = body ? Math.hypot(body.x - this.predictor.visualX, body.y - this.predictor.visualY) : Infinity;
        const inRange = body !== undefined && target !== null && view.self.alive && busy <= est && (dist <= view.self.attackRange + body.radius || this.attackPred.swing === target);
        const melee = inRange && dist - view.self.radius - body.radius <= 1.2;
        const syncThis = melee ? attackSync.syncMelee : attackSync.syncRanged;
        if (inRange && syncThis) {
          if (readyIn !== null) {
            const travelTicks = basicAttackTravelTicks(dist, body.radius, this.match.balance.operative.attack.projectileSpeed, this.match.tickRate);
            const predReadyTick = est + readyIn * this.match.tickRate;
            const nextReadyTick = this.attackServerReadyTick !== null && Math.abs(this.attackServerReadyTick - predReadyTick) <= 3
              ? this.attackServerReadyTick
              : predReadyTick;
            const syncPrep = (sudoPrepRenderTick(nextReadyTick, melee, travelTicks) - renderTick) / this.match.tickRate;
            const windupLead = melee ? attackSync.windupLeadMelee : attackSync.windupLeadRanged;
            if (syncPrep > 0 && syncPrep <= windupLead) {
              const clip: AttackClip = melee ? "attack_melee" : "attack_ranged";
              this.units.face(view.self.id, body.x, body.y, false);
              this.units.retimePrepAttack(view.self.id, target, syncPrep, nowSec, clip);
              this.sudoFx.onBasicWindupFrame(selfFigId, nowSec, view.self.id, melee, syncPrep);
              const trailCfg = prepTrailFor(attackSync, melee);
              if (trailCfg && syncPrep <= trailCfg.lead && director?.preparedAttackMarker != null) {
                ensurePrepWhipTrail(target, melee, syncPrep);
              }
              pulseHeavyCharge(body, 1 - syncPrep / windupLead);
            } else if (director?.preparedAttackMarker != null || this.attackPrepTrail) {
              cancelAttackPrep();
            }
          } else if (director?.preparedAttackMarker != null || this.attackPrepTrail) {
            cancelAttackPrep();
          }
        } else if (inRange) {
          if (this.attackPrepTrail) cancelAttackPrep();
          const prep = readyIn ?? (view.tick + view.self.attackReadyIn - est) / this.match.tickRate;
          if (prep > 0 && prep <= 0.185) {
            this.units.prepAttack(view.self.id, target, prep);
            pulseHeavyCharge(body, 1 - prep / 0.185);
          }
        } else if (director?.preparedAttackMarker != null || this.attackPrepTrail) {
          cancelAttackPrep();
        }
      } else if (!attackSync) {
        const readyIn = this.attackPred.nextReadySeconds(est, attackPredState, attackTargetAt, view.self.alive);
        const target = this.predictor.target ?? view.self.targetId;
        const prep = readyIn ?? (view.tick + view.self.attackReadyIn - est) / this.match.tickRate;
        const body = target === null ? undefined : this.lastPos.get(target);
        if (body && prep > 0 && prep <= 0.185 && view.self.alive && busy <= est
          && (this.attackPred.swing === target || Math.hypot(body.x - this.predictor.visualX, body.y - this.predictor.visualY) <= view.self.attackRange + body.radius)) {
          this.units.prepAttack(view.self.id, target, prep);
          pulseHeavyCharge(body, 1 - prep / 0.185);
        }
      }
      const omaCastBursts: (() => void)[] = [];
      if (isOma && this.omaCasts.length > 0) {
        if (!view.self.alive) {
          this.omaCasts.length = 0;
        } else {
          for (let ci = this.omaCasts.length - 1; ci >= 0; ci--) {
            const oc = this.omaCasts[ci];
            if (oc.isDash) {
              const moved = Math.hypot(this.predictor.visualX - oc.startX, this.predictor.visualY - oc.startY);
              if (moved > 0.14 || est >= oc.targetTick + 12) {
                const dx = oc.ax - oc.startX;
                const dy = oc.ay - oc.startY;
                omaCastBursts.push(() => {
                  this.triggerFigureCastFx(view.self.id, "move", this.predictor.visualX, this.predictor.visualY, dx, dy, oc.color, nowSec);
                  this.sudoFx.releaseCast(view.self.id, nowSec);
                });
                this.omaCasts.splice(ci, 1);
              } else {
                this.units.retimeDash(view.self.id, Math.max(0.01, (oc.targetTick - est) / this.match.tickRate), nowSec);
              }
            } else {
              const clk = oc.useEst ? est : renderTick;
              const timeLeft = (oc.targetTick - clk) / this.match.tickRate;
              const tPos = oc.targetId !== null ? this.lastPos.get(oc.targetId) : undefined;
              const ax = tPos ? tPos.x : oc.ax;
              const ay = tPos ? tPos.y : oc.ay;
              if (timeLeft <= OMA_RELEASE_EPS) {
                this.units.face(view.self.id, ax, ay, true);
                this.units.retimeCast(view.self.id, oc.clip as CastClip, 0, nowSec, true);
                this.castPred.releaseRenderSynced(oc.n, frameStart);
                if (!oc.isDirectStrike) {
                  if (oc.shapes.length > 0) {
                    for (const s of oc.shapes) if (s.main) this.holo.flash(s.shape, { color: oc.color, look: oc.look, opacity: 1 }, frameStart);
                  } else if (oc.castKind === "self") {
                    this.holo.flash(
                      { kind: "ring", x: this.predictor.visualX, y: this.predictor.visualY, inner: 0.72, outer: 1.15 },
                      { color: oc.color, look: oc.look, opacity: 1 },
                      frameStart,
                    );
                  }
                }
                const castKind = oc.castKind;
                const castColor = oc.color;
                omaCastBursts.push(() => {
                  this.triggerFigureCastFx(
                    view.self.id,
                    castKind,
                    this.predictor.visualX,
                    this.predictor.visualY,
                    ax - this.predictor.visualX,
                    ay - this.predictor.visualY,
                    castColor,
                    nowSec,
                  );
                  this.sudoFx.releaseCast(view.self.id, nowSec);
                });
                this.omaCasts.splice(ci, 1);
              } else {
                this.units.face(view.self.id, ax, ay, false);
                this.units.retimeCast(view.self.id, oc.clip as CastClip, timeLeft, nowSec, true);
              }
            }
          }
        }
      }
      const s0 = performance.now();
      this.syncUplinks(now / 1000, view, shown, states, renderTick, est);
      this.units.sync(draw, view.self.id, seconds, now / 1000, this.frustum);
      for (const burst of omaCastBursts) burst();
      for (const p of this.units.landings.splice(0)) {
        this.vfx.groundImpact(p.x, p.y, this.combat.reduced);
        this.matchAudio?.onWreckerLanding(p.x, p.y);
      }
      for (const p of this.units.despawns.splice(0)) this.matchAudio?.onWreckerDespawn(p.x, p.y);
      for (const attack of this.releases) this.releaseAttack(attack, now);
      this.releases.length = 0;
      this.pulseUplinkAccents();
      if (this.showcase.length > 0) this.updateShowcase(now / 1000, seconds);
      this.perf.syncMs += performance.now() - s0;
      // Camera: follow while locked or while the centre key is held.
      let follow = (this.locked || this.input.held.has("cameraCenter")) && view.self.alive ? { x: this.predictor.visualX, y: this.predictor.visualY } : null;
      if (this.debugFocus) {
        // Smoke run: glide (a camera operator, not the player's stiff follow).
        const k = Math.min(1, seconds * 2.5);
        follow = { x: this.rig.focusX + (this.debugFocus.x - this.rig.focusX) * k, y: this.rig.focusY + (this.debugFocus.y - this.rig.focusY) * k };
      }
      const pan = this.input.pan(this.settings.edgePan && !this.locked && !this.menu && !this.shop.open);
      this.rig.update(seconds, follow, pan.x, pan.y, this.settings.panSpeed);

      this.rig.drawImpact(now, h, this.settings.screenShake && !this.combat.reduced);
      this.bars.begin(this.rig.camera, seconds);
      this.plateOffsets.clear();
      this.plateBounds = [...this.hud.transients.fixedBounds];
      this.fx.plateOffsets = this.plateOffsets;
      const focus = this.predictor.target ?? view.self.targetId;
      const structureMargin = 12 * ws;
      const combatPlates = new Map<number, CombatPlate>();
      this.bars.layout = (id, x, height, y, width, operative) => {
        const p = this.rig.toScreen(x, height, y, w, h);
        if (!p.visible) return null;
        const edge = this.rig.toScreen(x + width / 2, height, y, w, h);
        const pixelsPerMetre = Math.abs(edge.x - p.x) * 2 / width;
        const half = Math.max((width + 0.09) * pixelsPerMetre / 2 + 1, operative ? 58 * ws : 0);
        const barHalfHeight = (id >= 1e6 ? 0.39 : operative ? 0.37 : 0.2) * pixelsPerMetre / 2 + 1;
        const unit = operative ? this.units.visuals.get(id)?.e : undefined;
        const hasMarks = unit && (unit.buffs.length > 0 || unit.effects.some(effect => effect.kind !== "shield"));
        const top = operative ? Math.max(barHalfHeight, (hasMarks ? 0.78 : 0.34) * pixelsPerMetre + 18 * ws) : barHalfHeight;
        if (p.x + half < 0 || p.x - half > w) return null;
        const structure = id >= 1e6;
        const bossEntity = !structure && !operative ? this.units.visuals.get(id)?.e : undefined;
        const tallBoss = bossEntity !== undefined && (bossEntity.subtype === "wrecker" || bossEntity.subtype === "mech");
        const offset = clampUnitPlate(p.x, p.y, half, top, barHalfHeight, w, h, this.hud.transients.fixedBounds, structure ? structureMargin : 2);
        const plate = { ...offset, priority: id === view.self.id ? 3 : !structure && id === focus ? 2 : operative ? 1 : 0 };
        this.plateOffsets.set(id, plate);
        if (operative || structure || tallBoss || id === focus) combatPlates.set(id, plate);
        if (id === view.self.id) {
          const feet = this.rig.toScreen(x, 0, y, w, h);
          this.plateBounds.push({ left: feet.x - half, right: feet.x + half, top: p.y + 6 * ws, bottom: feet.y + half * 0.65 });
          this.plateBounds.push(...this.combat.numbers.personalBounds);
        }
        return { x: 2 * offset.x / w, y: -2 * offset.y / h };
      };
      reflectStructure(shown.structures, this.rig.focusX, this.rig.focusY);
      this.structures.update(shown.structures, (x, y) => this.fog.at(x, y), this.bars, now / 1000, seconds);
      this.units.bars(this.bars, view.team, view.self.id, this.settings.lastHitMarker ? view.self.attackDamage : null, focus);
      separateCombatPlates(combatPlates, w, h, this.hud.transients.fixedBounds, 24 * ws, {
        leadX: 24 * ws,
        leadY: 16 * ws,
        operativeLimit: 78 * ws,
        structureMargin,
        sides: this.plateSmoother.sides,
      });
      this.plateSmoother.apply(combatPlates, seconds, w, h, structureMargin);
      for (const plate of this.plateOffsets.values()) this.plateBounds.push(plate.box);
      this.bars.end(combatPlates, w, h, structureMargin);
      this.updateObjectives(view, shown, renderTick, seconds, w, h);
      this.matchAudio?.onFrame(view, shown, states, renderTick, this.lastWorldState, this.rig.focusX, this.rig.focusY, this.rig.distance / CAMERA.zoomDefault);

      const surface = this.hud.transientSurface();
      const fieldOpen = surface === "match";
      this.firstProgramGuide?.view.draw(fieldOpen && this.firstProgramGuide.state === "available");
      const position = { x: this.predictor.visualX, y: this.predictor.visualY };
      this.moveGuide?.view.draw(moveGuideAnchor(view.self, position, fieldOpen), this.rig, w, h);

      // Hover, cursor, held right button.
      this.pickFrame = { view, states };
      this.hovered = this.pick(view, states, w, h);
      const hv = this.hovered;
      if (hv) {
        this.hoverRing.visible = true;
        this.hoverRing.position.set(hv.x, 0.05, hv.y);
        this.hoverRing.scale.setScalar(hv.radius + 0.35);
        (this.hoverRing.material as THREE.MeshBasicMaterial).color.setHex(hv.team === view.team ? 0xffffff : hv.attackable ? MARKER_ATTACK : 0x7a8090);
      } else {
        this.hoverRing.visible = false;
      }
      const cursor = this.aMode ? "attackMove" : hv !== null && hv.team !== view.team && hv.attackable ? "attack" : "none";
      this.canvas.classList.toggle("cursor-attack", cursor === "attack");
      this.canvas.classList.toggle("cursor-amove", cursor === "attackMove");
      this.input.cursor(cursor);
      if (this.rightDrag && this.input.buttons.has(2)) {
        const p = this.groundUnderMouse(w, h);
        const t = performance.now();
        if (p && t - this.rightDrag.at >= 110 && Math.hypot(p.x - this.rightDrag.lastX, p.y - this.rightDrag.lastY) > 0.4) {
          this.rightDrag = { lastX: p.x, lastY: p.y, at: t };
          this.orderMove(p.x, p.y, false, t);
        }
      }

      // Range circles: own range while aiming an attack-move; a tower that targets you; enemy towers you approach.
      const keep = new Set<string>();
      if (this.aMode && view.self.alive) {
        const extra = Math.max(0, this.predictor.radius - 0.5);
        this.effects.circle("own", this.predictor.visualX, this.predictor.visualY, this.predictor.range + extra + 0.5, 0xffffff, 0.5);
        keep.add("own");
      }
      for (const s of shown.structures) {
        if (s.team === view.team || s.status !== "up") continue;
        const targetingMe = s.targetId !== null && s.targetId === view.self.id;
        const d = Math.hypot(s.x - this.predictor.x, s.y - this.predictor.y);
        const reach = s.attackRange + this.predictor.radius;
        if (targetingMe || (view.self.alive && d < reach + 4)) {
          const name = `tower:${s.mapId}`;
          this.effects.circle(name, s.x, s.y, reach, TOWER_RANGE, targetingMe ? 0.95 : 0.3);
          keep.add(name);
          // The aim line under the same rule as the ring: from the muzzle to what the tower shoots at.
          const t = s.targetId !== null ? this.lastPos.get(s.targetId) : undefined;
          const aim = this.structures.aimOf(s.id);
          if (t && aim) {
            this.effects.line(name, aim.from, t.x, 0.9, t.y, TOWER_RANGE, targetingMe ? 0.85 : 0.35);
            keep.add(`line:${name}`);
          }
        }
      }
      this.effects.hideCirclesExcept(keep);

      // Programs: the predicted basic attack, world holograms, the aim preview, the action bar, the shop.
      const selfPos = view.self.alive ? { x: this.predictor.visualX, y: this.predictor.visualY } : null;
      if (fired) {
        const tp = firingTarget !== null ? this.lastPos.get(firingTarget) : undefined;
        const dx = tp ? tp.x - this.predictor.visualX : this.predictor.facingX;
        const dy = tp ? tp.y - this.predictor.visualY : this.predictor.facingY;
        const l = Math.hypot(dx, dy) || 1;
        const melee = firedMeleeOverride ?? (tp !== undefined && l - view.self.radius - tp.radius <= 1.2);
        this.matchAudio?.onOwnAttack(this.predictor.visualX, this.predictor.visualY, view.self.attackRange, firingTarget, melee);
        const figId = this.figureIdOfEntity(view.self.id);
        const color = TEAM_COLOR[view.team];
        const secPos = this.muzzleOfOperative(view.self.id, figId, this.predictor.visualX, this.predictor.visualY, dx, dy, this.fxTmp);
        const combo = this.units.figureOf(view.self.id)?.director.lastAttackVariant ?? 0;
        const trailCfg = prepTrailFor(attackSync, melee);
        if (trailCfg) {
          const activePrepTrail = this.attackPrepTrail?.active ? this.attackPrepTrail : null;
          this.attackPrepTrail = null;
          const sampleH = trailCfg.maxSampleHeight !== null ? Math.min(trailCfg.maxSampleHeight, this.fxTmp.y) : this.fxTmp.y;
          if (!activePrepTrail) {
            this.figureFx.startAttackTrail(nowSec, view.self.id, figId, melee ? "melee" : "ranged", color, this.predictor.visualX, this.predictor.visualY, dx, dy, { x: this.fxTmp.x, h: sampleH, y: this.fxTmp.z }, combo);
          } else {
            const minR = trailCfg.minReleaseRadius;
            const rRel = minR > 0 ? Math.hypot(this.fxTmp.x - activePrepTrail.originX, this.fxTmp.z - activePrepTrail.originY) : minR;
            if (rRel >= minR) {
              this.figureFx.pushSample(activePrepTrail, this.fxTmp.x, sampleH, this.fxTmp.z);
            }
            if (trailCfg.freezeAgeFraction !== null) {
              activePrepTrail.born = Math.min(activePrepTrail.born, nowSec - activePrepTrail.life * trailCfg.freezeAgeFraction);
            }
          }
        } else if (melee) {
          this.figureFx.startAttackTrail(nowSec, view.self.id, figId, "melee", color, this.predictor.visualX, this.predictor.visualY, dx, dy, { x: this.fxTmp.x, h: Math.min(1.46, this.fxTmp.y), y: this.fxTmp.z }, combo);
        }
        if (!melee) {
          const shot = this.attackPred.muzzlePoint(this.fxTmp, firedFlight ?? undefined);
          if (shot) shot.amplified = !!tp && view.self.attackDamage >= tp.maxIntegrity * 0.15;
        } else if (hidesMeleeBolt(figId)) {
          this.attackPred.hideLastBolt(firedFlight ?? undefined);
        }
        if (!heroFxKitOf(figId)) this.vfx.figureMuzzle(figId, this.fxTmp.x, this.fxTmp.y, this.fxTmp.z, dx, dy, color, secPos);
        if (heroFxKitOf(figId)) {
          if (melee) {
            this.sudoFx.onBasicMeleeRelease(figId, nowSec, view.self.id, this.predictor.visualX, this.predictor.visualY, dx, dy, color, combo);
          } else {
            this.sudoFx.onBasicRangedRelease(figId, nowSec, view.self.id, this.predictor.visualX, this.predictor.visualY, this.fxTmp.x, this.fxTmp.y, this.fxTmp.z, dx, dy, color, combo);
          }
        }
        const targetSnap = tp && firingTarget !== null ? { id: firingTarget, x: tp.x, h: tp.radius > 1 ? 2.2 : this.isOperative(firingTarget) ? 1.15 : 0.6, y: tp.y } : null;
        this.figureFx.observeBasicAttack(
          { now: now / 1000, tick: Math.round(est), unitId: view.self.id, figureId: figId, teamColor: color, muzzle: { x: this.fxTmp.x, h: this.fxTmp.y, y: this.fxTmp.z }, primaryTargetId: firingTarget },
          targetSnap,
        );
        if (this.pendingShotClick !== null) this.pendingShotFrame = this.pendingShotClick;
      }
      this.attackPred.draw();
      if (heroFxKitOf(selfFigId)) {
        const combo = this.units.figureOf(view.self.id)?.director.lastAttackVariant ?? 0;
        for (const s of this.attackPred.shots) {
          if (s.awaitingMuzzle || s.hideBolt || s.withdrawn !== null) continue;
          this.sudoFx.onBasicShotFrame(selfFigId, nowSec, OWN_SHOT_ID + s.firedTick, s.x, s.h, s.y, s.dx, s.dy, TEAM_COLOR[view.team], combo);
        }
      }
      this.pendingShotClick = fired ? null : this.pendingShotClick;
      this.holo.begin();
      this.programLaunch.begin();
      const others = states.flatMap(s => {
        if (this.hidden.has(s.e.id) || s.e.id === view.self.id) return [];
        const sample = s.e.kind === "projectile" ? this.shotContacts.sample(s, ip?.b ?? null, renderTick) : s;
        return sample ? [sample] : [];
      });
      this.fx.draw(view, shown, others, renderTick, selfPos, this.rig, w, h, (id) => this.castPred.covers(id), ownConcealed);
      // The own casts in the present: wind-ups, shots, zones and telegraphs ahead of the server (castPredict.ts).
      const drawnUnits: DrawnUnit[] = [];
      for (const s of others) if (s.e.kind === "operative" || s.e.kind === "drone" || s.e.kind === "neutral") drawnUnits.push({ id: s.e.id, x: s.x, y: s.y, radius: s.e.radius, team: s.e.team, kind: s.e.kind });
      for (const s of shown.structures) if (s.status === "up") drawnUnits.push({ id: s.id, x: s.x, y: s.y, radius: s.radius, team: s.team, kind: "structure" });
      let predBoltSeq = 0;
      const predicted = this.castPred.draw(
        est,
        frameStart,
        selfPos ? { x: selfPos.x, y: selfPos.y, r: view.self.radius } : null,
        drawnUnits,
        (id) => {
          const p = this.lastPos.get(id);
          return p && !this.hidden.has(id) ? { x: p.x, y: p.y, r: p.radius } : null;
        },
        TEAM_COLOR[view.team],
        (shape, style, shot) => {
          const outShape = shape.kind === "bolt" && shot ? this.programBolt(shot, view.self.id, shape) : shape;
          if (outShape.kind === "bolt" && heroFxKitOf(selfFigId)) {
            this.sudoFx.onProgramProjectileFrame(selfFigId, nowSec, 900 + predBoltSeq++, outShape.x, outShape.height ?? 1.12, outShape.y, outShape.dx, outShape.dy, TEAM_COLOR[view.team]);
          }
          if (this.ownTelegraphPlain) {
            this.plainTelegraph.color = style.color;
            this.plainTelegraph.opacity = (style.opacity ?? 1) * 0.6;
            this.holo.draw(outShape, this.plainTelegraph);
          } else this.holo.draw(outShape, style);
        },
        renderTick,
      );
      this.notePredictedEffects(predicted.effect, predicted.object);
      this.drawQueuedCast(view);
      let previewSlot: number | null = null;
      if (this.aiming) {
        const input = this.aimInput(this.aiming.info);
        if (input) {
          const r = aimCast(input);
          this.lastAim = r;
          if (fieldOpen && view.self.alive && r.shapes.length) previewSlot = this.aiming.slot;
          const color = TEAM_COLOR[view.team];
          for (const s of r.shapes) {
            this.holo.draw(s.shape, s.main ? { color, look: this.ownTelegraphPlain ? "none" : this.aiming.info.look, opacity: 0.6, invalid: r.reason !== null } : { color: 0xffffff, look: "none", opacity: 0.45, invalid: r.reason !== null });
          }
          if (this.aiming.pressedAt !== null) {
            this.pendingPreview = this.aiming.pressedAt;
            this.aiming.pressedAt = null;
          }
        }
      }
      this.firstCastGuide?.draw(firstCastGuideModel(this.firstCastDone, previewSlot, (action) => this.keys.label(action)));
      if (this.scripts) {
        // What the player's own script drew: this client's eyes only, under the game's own marks.
        const drawn = this.scripts.overlay.frame(view.tick, (id) => this.scriptBody(id, view, selfPos));
        this.scriptOverlay.ground(this.holo, drawn);
        this.scriptOverlay.texts(drawn, this.rig, w, h);
      }
      this.holo.end(frameStart, this.units.hasFallenOperative);
      this.noteOwnEffects();
      this.bar.assign(view);
      this.bar.update(view, (id) => this.slotStatus(id), frameStart);
      this.autoBuy?.onView(view.self, this.shop.purchasing, performance.now());
      this.shop.update(view);
      this.recap.update(shown, this.killer);
      if (view.self.alive) this.killer = null;

      this.fog.ease(seconds);
      if (this.fog.dirty) {
        this.mapView.fogTexture.needsUpdate = true;
        this.fog.dirty = false;
      }
      this.updateNames(view, states, w, h);
      this.hud.update(view, shown, frameStart, this.shop.hasAffordablePurchase(view.self), presented, ownHp, ownConcealed);
      const layout = this.hud.transients;
      layout.sync(surface);
      if (this.laneGuide) {
        const { model, view: guide } = this.laneGuide;
        const marks = fieldOpen && view.self.alive ? model.marks : null;
        if (guide.draw(marks, position, this.rig, w, h, this.keys.label("cameraCenter"), () => layout.occupiedBounds())) {
          layout.sync(surface);
        }
      }
      if (frameStart - this.lastMinimap > 100) {
        this.lastMinimap = frameStart;
        this.minimap.draw(
          view,
          view.self.alive ? { x: this.predictor.visualX, y: this.predictor.visualY } : null,
          this.rig.footprint(),
          this.lastWorldState ? minimapMarks(this.lastWorldState, this.match.tickRate) : [],
          frameStart,
        );
      }
    }
    if (this.settings.damageNumbers) this.combat.numbers.draw(frameStart, this.rig, w, h, this.combat.reduced, this.units.visuals, this.contactViews.current?.structures ?? [], this.plateBounds, this.hud.transients.fixedBounds);
    else this.combat.numbers.clear();
    this.effects.update(frameStart, this.rig, w, h, this.combat.numbers.personalBounds);
    // Dynamic ability, projectile, and combat lights cast onto the wet road and nearby fighters.
    beginCombatLights(frameStart / 1000);
    if (this.worldDetail !== "low") {
      const activeView = this.contactViews.current ?? this.latest;
      if (activeView) {
        for (const z of activeView.zones) {
          pushCombatLight(z.x, 0.45, z.y, Math.min(2.8, Math.max(1.5, z.radius * 0.95)), TEAM_COLOR[z.team], 0.72, 1.5);
        }
      }
      for (const vis of this.units.visuals.values()) {
        if (!vis.group.visible) continue;
        const p = vis.group.position;
        if (vis.e.kind === "projectile") {
          const hex = vis.team === "N" ? 0x44d2ff : TEAM_COLOR[vis.team];
          pushCombatLight(p.x, Math.max(0.55, p.y), p.z, 1.85, hex, 0.78, 2.0);
        } else if (vis.e.kind === "operative" && vis.team !== "N") {
          const casting = vis.e.casting !== null;
          pushCombatLight(p.x, 0.70, p.z, casting ? 2.1 : 1.35, TEAM_COLOR[vis.team], casting ? 0.68 : 0.22, casting ? 1.4 : 0.45);
        }
      }
    }
    endCombatLights(this.rig.focusX, this.rig.focusY);
    this.submitPresence();

    // Tracers behind the basic shots in flight (Program shots are holograms with their own tails).
    const sudoNow = now / 1000;
    for (const vis of this.units.visuals.values()) {
      if (vis.e.kind === "projectile" && (vis.e.subtype === "program" || vis.e.subtype === "homing") && vis.group.visible && heroFxKitOf(this.figureIdOfEntity(vis.e.sourceId ?? null))) {
        const p = vis.group.position;
        this.sudoFx.onProgramProjectileFrame(this.figureIdOfEntity(vis.e.sourceId ?? null), sudoNow, vis.e.id, p.x, Math.max(0.85, p.y), p.z, Math.sin(vis.yaw), Math.cos(vis.yaw), TEAM_COLOR[vis.team]);
      }
      if (vis.e.kind === "projectile" && vis.e.subtype === "basic" && vis.group.visible) {
        const shooter = this.figureIdOfEntity(vis.e.sourceId ?? null);
        if (heroFxKitOf(shooter)) {
          const p = vis.group.position;
          const combo = this.units.figureOf(vis.e.sourceId ?? -1)?.director.lastAttackVariant ?? 0;
          this.sudoFx.onBasicShotFrame(shooter, sudoNow, vis.e.id, p.x, p.y, p.z, Math.sin(vis.yaw), Math.cos(vis.yaw), TEAM_COLOR[vis.team], combo);
          if (heroKitReplaces(shooter, "shotBolt")) vis.body.visible = false;
        }
      }
      if (heroFxKitOf(vis.figureId) && vis.e.kind === "operative" && vis.group.visible) {
        this.sudoFx.onFigureFrame(vis.figureId, sudoNow, vis.e.id, vis.x, vis.y, TEAM_COLOR[vis.team], this.kitBoneWorld);
        // The wake belongs to a dash the figure plays, not to any fast frame: an uneven frame while walking
        // used to put the dash light and its road reflection under it.
        if (vis.figure?.director.chosen === "dash" && vis.speed > 8.5 && vis.speed < 42) {
          this.sudoFx.onDashFrame(vis.figureId, sudoNow, vis.e.id, vis.x, vis.y, vis.stepX, vis.stepY, TEAM_COLOR[vis.team]);
        }
      }
      if (!vis.shot?.bolt || !vis.group.visible) continue;
      const p = vis.group.position;
      this.vfx.trail(vis.e.id, p.x, p.y, p.z, TEAM_COLOR[vis.team], this.units.biteSources.has(vis.e.sourceId ?? -1) ? 0.16 : 0.11);
    }
    const prepFigure = this.attackPrepTrail?.active && this.latest ? this.figureIdOfEntity(this.latest.self.id) : null;
    const prepBone = this.sudoFx.prepBoneOf(prepFigure);
    if (this.attackPrepTrail && this.latest && prepBone) {
      if (this.units.boneWorld(this.latest.self.id, prepBone, this.fxTmp)) {
        const age = Math.min(1, Math.max(0, (sudoNow - this.attackPrepTrail.born) / Math.max(0.05, this.attackPrepTrail.life * 0.4)));
        this.sudoFx.onBasicPrep(prepFigure, sudoNow, this.latest.self.id, this.fxTmp.x, this.fxTmp.y, this.fxTmp.z, TEAM_COLOR[this.latest.team], age);
      }
    }
    this.figureFx.update(sudoNow, seconds);
    this.figureFxRenderer.update(sudoNow, this.figureFx, this.rig.camera, this.fxHost);
    this.uplinkFxRenderer.update(sudoNow, this.uplinkTracker, this.rig.camera);
    this.sudoFx.update(sudoNow, seconds, this.rig.camera, this.figureSpots());
    this.vfx.update(seconds, this.rig.camera);
    this.updateHoles(w, h);
    const r0 = performance.now();
    const timed = this.beginGpuTimer();
    this.renderer.info.reset();
    this.stand?.before(now / 1000, seconds);
    updateShownMatrices(this.scene);
    this.kitView?.update(this.rig.focusX, this.rig.focusY, frameStart, this.rig.camera);
    beginSkeletonFrame();
    try {
      if (this.kitView?.group.visible) this.streetOptics?.draw(this.renderer, this.scene, this.rig.camera, frameStart);
      if (this.heroDepth) {
        const res = outlineUniforms.resolution.value;
        const dpr = this.renderer.getPixelRatio();
        this.heroDepth.draw(this.renderer, this.scene, this.rig.camera, matchHeroDepthRim, res.x, res.y, 1.9 * dpr, 0.22);
      }
      this.coreOcclusion.draw(this.renderer, this.rig.camera);
      this.actorRim?.draw(this.renderer, this.scene, this.rig.camera);
      if (this.bloom && this.kitView?.group.visible) this.bloom.draw(this.renderer, this.scene, this.rig.camera);
      else this.renderer.render(this.scene, this.rig.camera);
      this.bars.render(this.renderer, this.rig.camera);
    } finally {
      endSkeletonFrame();
    }
    this.stand?.after();
    if (this.stand?.done) this.stand = null;
    if (this.latest && (this.stand || this.warmFrames > 0)) this.warmFrames++;
    this.matchAudio?.submittedFrame();
    if (timed && this.gpuTimer) (this.renderer.getContext() as WebGL2RenderingContext).endQuery(this.gpuTimer.ext.TIME_ELAPSED_EXT);
    this.perf.renderMs += performance.now() - r0;
    this.perf.calls += this.renderer.info.render.calls;
    this.perf.triangles += this.renderer.info.render.triangles;
    const done = performance.now();
    if (this.pendingFrameInput !== null) {
      this.stats.inputToFrame.push(done - this.pendingFrameInput);
      this.pendingFrameInput = null;
    }
    if (this.pendingPreview !== null) {
      this.stats.castKeyToPreview.push(done - this.pendingPreview);
      this.pendingPreview = null;
    }
    if (this.pendingConfirm !== null) {
      this.stats.castReleaseToConfirm.push(done - this.pendingConfirm);
      this.pendingConfirm = null;
    }
    if (this.pendingShotFrame !== null) {
      this.stats.attackClickToShot.push(done - this.pendingShotFrame);
      this.pendingShotFrame = null;
    }
    for (const c of this.pendingEffect) this.stats.castReleaseToEffect.push(done - c.at);
    for (const c of this.pendingObject) this.stats.castReleaseToObject.push(done - c.at);
    this.pendingEffect.length = 0;
    this.pendingObject.length = 0;
    this.stats.frames++;
    this.stats.frameMsMax = Math.max(this.stats.frameMsMax, done - frameStart);
    this.perf.frames++;
    this.perf.frameMs += done - frameStart;
    this.fpsWindow.push(now);
    while (this.fpsWindow.length > 0 && this.fpsWindow[0] < now - 1000) this.fpsWindow.shift();
    this.stats.fps = this.fpsWindow.length;
  };

  /** The release-to-effect measurements for what the cast prediction drew this frame (by command number). */
  private notePredictedEffects(effect: number[], object: number[]): void {
    for (const n of effect) {
      const c = this.sentCasts.find((x) => x.n === n);
      if (c && !c.effect) {
        c.effect = true;
        this.pendingEffect.push(c);
      }
    }
    for (const n of object) {
      const c = this.sentCasts.find((x) => x.n === n);
      if (c && !c.object) {
        c.object = true;
        this.pendingObject.push(c);
      }
    }
  }

  // -------------------------------------------------------------------------------------------------------------
  // Recast stages

  private ticks(seconds: number): number {
    return seconds <= 0 ? 0 : Math.max(1, Math.round(seconds * this.match.tickRate));
  }

  /**
   * The recast stage a Program is at as the client counts it now: right after an own cast the stage that cast
   * opens (until the views show it), otherwise the view's, with the time left counted down on the client's clock.
   * `stage` 0 means no further stage is pending.
   */
  private stageNow(id: string, info: ProgramInfo | null): { stage: number; of: number; left: number; total: number } {
    const none = { stage: 0, of: info ? info.stages.length : 1, left: 0, total: 0 };
    if (!info || info.stages.length < 2) return none;
    const est = this.estNow();
    const total = this.ticks(info.recastWindow);
    const pred = this.predictedStage.get(id);
    if (pred && est < pred.validUntil) return pred.stage > 0 ? { stage: pred.stage, of: info.stages.length, left: Math.max(0, pred.windowEnd - est), total } : none;
    const v = this.latest;
    const st = v?.self.programs.find((p) => p.id === id);
    if (!v || !st || st.stage === 0) return none;
    const left = st.stageTicksLeft - (est - v.tick);
    // A cast now reaches the core about one window later: a stage about to close counts as closed.
    if (left <= this.match.windowTicks / 2) return none;
    return { stage: st.stage, of: info.stages.length, left, total };
  }

  /** After an own cast of a recast Program: the stage it opens, until the views catch up. */
  private noteStageCast(info: ProgramInfo, stage: number, est: number): void {
    if (info.stages.length < 2) return;
    const windup = this.ticks(info.castSeconds);
    const next = stage + 1 < info.stages.length ? stage + 1 : 0;
    this.predictedStage.set(info.id, {
      stage: next,
      until: est + windup + this.ticks(info.recastWindow),
      windowEnd: est + windup + this.ticks(info.recastWindow),
      total: this.ticks(info.recastWindow),
      validUntil: est + windup + 2 * this.match.windowTicks + 9,
    });
  }

  // -------------------------------------------------------------------------------------------------------------
  // Queued cast: a targeted Program out of range walks into range first

  /**
   * A targeted cast on a unit out of reach: the Operative walks towards the unit and casts as soon as it is in
   * range. Any order of the player's own (move, stop, attack, attack-move, another cast, Esc) ends it; so does the
   * unit leaving sight (with a message). The core has no such order: this is the client's, and scripts have to do
   * the same themselves.
   */
  private queueCast(slot: number, info: ProgramInfo, target: AimUnit): void {
    this.dropHeldAttack();
    this.castPred.ownerActed(this.estNow());
    this.castQueue.queue(slot, info, target.id, this.orderStamp);
    this.updateQueuedCast(this.estNow(), performance.now());
  }

  /** Ends the queued cast (an order of the player's own); with a reason the player is told why. */
  private cancelQueuedCast(reason: string | null): void {
    if (!this.castQueue.current) return;
    this.castQueue.cancel();
    if (reason) this.hud.toast(reason);
  }

  /** Every frame: walk on towards the unit, cast once in range, or give up. */
  private updateQueuedCast(est: number, nowMs: number): void {
    const q = this.castQueue.current;
    const v = this.latest;
    if (!q || !v) return;
    const unit = v.entities.find((x) => x.id === q.target);
    const tower = unit ? undefined : v.structures.find((x) => x.id === q.target && x.status === "up" && x.visible);
    const pos = this.lastPos.get(q.target);
    const seen = (unit !== undefined || tower !== undefined) && !this.hidden.has(q.target) && pos !== undefined;
    const kind = unit ? unit.kind : "structure";
    const team = unit ? unit.team : (tower?.team ?? "N");
    const radius = unit ? unit.radius : (tower?.radius ?? 0.5);
    const s = this.statesNow.get(q.target);
    const stage = this.stageNow(q.info.id, q.info).stage;
    const input = this.aimInput(q.info);
    if (!input) return;
    const probe = (tx: number, ty: number): AimResult => aimCast({ ...input, stage, cx: tx, cy: ty, hovered: { id: q.target, x: tx, y: ty, radius, team, kind } });
    const step = this.castQueue.step({
      est,
      alive: v.self.alive,
      sx: this.predictor.x,
      sy: this.predictor.y,
      target: seen && pos ? { x: pos.x, y: pos.y, radius, dx: s?.dx ?? 0, dy: s?.dy ?? 0, moveSpeed: unit?.moveSpeed ?? 0 } : null,
      died: this.deadUnits.has(q.target),
      castRange: q.info.stages[Math.min(stage, q.info.stages.length - 1)].castRange,
      // The unit is drawn 1.5 windows in the past, and a cast applies about one window from now.
      aheadTicks: this.timeline.delay + this.match.windowTicks,
      tickRate: this.match.tickRate,
      check: (tx, ty) => probe(tx, ty).reason,
    });
    if (step.kind === "cancel") {
      if (step.reason) this.hud.toast(step.reason);
    } else if (step.kind === "move") {
      this.orderMove(step.x, step.y, false, nowMs, true);
    } else if (step.kind === "cast") {
      const r = probe(step.x, step.y);
      if (!r.cmd) return;
      // Stop where it casts (the walk was the client's), and cast.
      const stop = this.send({ type: "stop" });
      this.predictor.issueStop(stop, est);
      this.sendCast(step.queued.slot, step.queued.info, r, stage, nowMs);
      const c = this.sentCasts[this.sentCasts.length - 1];
      if (c) c.queued = step.queued;
    }
  }

  /** The queued cast on screen: its range around the Operative and the mark on its unit. */
  private drawQueuedCast(view: PlayerView): void {
    const q = this.castQueue.current;
    if (!q || !view.self.alive) return;
    const pos = this.lastPos.get(q.target);
    const color = TEAM_COLOR[view.team];
    const st = q.info.stages[Math.min(this.stageNow(q.info.id, q.info).stage, q.info.stages.length - 1)];
    this.holo.draw({ kind: "range", x: this.predictor.visualX, y: this.predictor.visualY, radius: st.castRange }, { color: 0xffffff, look: "none", opacity: 0.45 });
    if (pos) this.holo.draw({ kind: "target", x: pos.x, y: pos.y, radius: pos.radius }, { color, look: q.info.look, opacity: 0.85 });
  }

  /**
   * The release-to-effect measurements: the first frame that draws a wind-up or a new object of an own Program
   * counts for the oldest cast of that Program still waiting for one.
   */
  private noteOwnEffects(): void {
    const d = this.fx.ownDrawn;
    // A cast the server dropped without a word (a later action in the same window) must not take a later cast's
    // effect: only casts of the last three seconds wait.
    const since = performance.now() - 3000;
    const waiting = (program: string, flag: "effect" | "object"): SentCast | undefined => this.sentCasts.find((c) => c.program === program && !c[flag] && c.at > since);
    for (const program of d.windups) {
      const c = waiting(program, "effect");
      if (c) {
        c.effect = true;
        this.pendingEffect.push(c);
      }
    }
    for (const o of d.objects) {
      if (this.ownObjects.has(o.id)) continue;
      this.ownObjects.add(o.id);
      if (this.ownObjects.size > 400) this.ownObjects.delete(this.ownObjects.values().next().value as number);
      const c = waiting(o.program, "object");
      if (!c) continue;
      c.object = true;
      this.pendingObject.push(c);
      if (!c.effect) {
        c.effect = true;
        this.pendingEffect.push(c);
      }
    }
  }

  /** Name tags over Operatives. */
  private updateNames(view: PlayerView, states: EntityState[], w: number, h: number): void {
    const seen = this.namesSeen;
    seen.clear();
    const cutouts = this.nameCutouts;
    for (const s of states) {
      if (s.e.kind !== "operative" || this.hidden.has(s.e.id)) continue;
      const own = s.e.id === view.self.id;
      const x = own ? this.predictor.visualX : s.x;
      const y = own ? this.predictor.visualY : s.y;
      let tag = this.names.get(s.e.id);
      if (!tag) {
        tag = document.createElement("div");
        tag.className = `nametag team-${s.e.team}${own ? " own" : ""}`;
        tag.textContent = this.match.roster[s.e.seat]?.name ?? "";
        this.overlay.appendChild(tag);
        this.names.set(s.e.id, tag);
      }
      let cached = this.nameStyles.get(tag);
      if (!cached) {
        cached = { display: "", zIndex: "", mask: "", transform: "" };
        this.nameStyles.set(tag, cached);
      }
      seen.add(s.e.id);
      // A row of buff badges or status glyphs sits between the bar and the name: the name moves up over it. The
      // offsets are metres above the bar, so plate, glyphs and bar keep their places at every zoom.
      const marks = own ? view.self.alive && view.self.buffs.length > 0 : s.e.buffs.length > 0 || s.e.effects.some((f) => f.kind !== "shield");
      const size = Math.max(1, s.e.radius / this.match.balance.operative.radius);
      const p = this.rig.toScreen(x, 2.35 * size + (this.units.figureOf(s.e.id)?.barLift ?? 0) + 0.22 + (marks ? 0.44 : 0), y, w, h);
      const offset = this.plateOffsets.get(s.e.id);
      if (!offset) {
        if (cached.display !== "none") {
          cached.display = "none";
          tag.style.display = "none";
        }
        continue;
      }
      const zIndex = String(offset.priority);
      if (cached.zIndex !== zIndex) {
        cached.zIndex = zIndex;
        tag.style.zIndex = zIndex;
      }
      p.y += offset.y;
      p.x += offset.x;
      // DOM names sit above the world canvas. In a packed group keep the protected
      // plates' pixels clear even after a neighbour has exhausted its bounded offset.
      cutouts.length = 0;
      if (offset.priority < 2) for (const other of this.plateOffsets.values()) {
        const b = other.box, a = offset.box;
        if (other.priority < 2 || a.left >= b.right || a.right <= b.left || a.top >= b.bottom || a.bottom <= b.top) continue;
        cutouts.push(`linear-gradient(black,black) calc(50% + ${(b.left+b.right)/2-p.x}px) calc(100% + ${b.bottom-p.y}px) / ${b.right-b.left}px ${b.bottom-b.top}px no-repeat`);
      }
      const mask = cutouts.length ? `linear-gradient(black,black) subtract, ${cutouts.join(", ")}` : "";
      if (cached.mask !== mask) {
        cached.mask = mask;
        tag.style.mask = mask;
      }
      const transform = `translate(${p.x.toFixed(1)}px, ${p.y.toFixed(1)}px) translate(-50%, -100%)`;
      if (cached.transform !== transform) {
        cached.transform = transform;
        tag.style.transform = transform;
      }
      if (cached.display !== "") {
        cached.display = "";
        tag.style.display = "";
      }
    }
    for (const [id, tag] of this.names) {
      if (!seen.has(id)) {
        tag.remove();
        this.names.delete(id);
      }
    }
  }

  /** For tests and the smoke run: positions and screen projection. */
  debug(): {
    predicted: { x: number; y: number };
    server: { x: number; y: number; alive: boolean } | null;
    toScreen(x: number, y: number): { x: number; y: number };
    tick: number;
    corrections: Predictor["stats"];
    team: TeamName;
    aMode: boolean;
    presses: number[];
    mode: string;
    credits: number;
    entities: { id: number; kind: string; subtype: string; team: string; x: number; y: number; sx: number; sy: number; onScreen: boolean }[];
  } {
    const v = this.latest;
    const entities = (v?.entities ?? []).map((e) => {
      const p = this.lastPos.get(e.id) ?? { x: e.x, y: e.y };
      const s = this.rig.toScreen(p.x, 0.4, p.y, this.width, this.height);
      return { id: e.id, kind: e.kind, subtype: e.subtype, team: e.team, x: p.x, y: p.y, sx: s.x, sy: s.y, onScreen: s.visible && s.x > 0 && s.y > 0 && s.x < this.width && s.y < this.height };
    });
    return {
      predicted: { x: this.predictor.visualX, y: this.predictor.visualY },
      server: v ? { x: v.self.x, y: v.self.y, alive: v.self.alive } : null,
      toScreen: (x: number, y: number) => this.rig.toScreen(x, 0, y, this.width, this.height),
      tick: v?.tick ?? 0,
      corrections: this.predictor.stats,
      team: this.match.team,
      aMode: this.aMode,
      presses: this.input.presses.slice(),
      mode: this.predictor.mode,
      credits: v?.self.credits ?? 0,
      entities,
    };
  }

  /** For the smoke run: the figures on screen and the sound. */
  assetDebug(): {
    figures: { id: number; seat: number; team: string; figure: string | null; clip: string | null; placeholder: boolean; x: number; y: number; sx: number; sy: number; onScreen: boolean }[];
    frame: UnitLayer["figureFrame"];
    library: ReturnType<FigureLibrary["report"]> | null;
    audio: ReturnType<AudioEngine["report"]> | null;
  } {
    const out = [];
    for (const vis of this.units.visuals.values()) {
      if (vis.key !== "operative") continue;
      const s = this.rig.toScreen(vis.x, 1.0, vis.y, this.width, this.height);
      out.push({
        id: vis.e.id,
        seat: vis.e.seat,
        team: vis.team,
        figure: vis.figureId,
        clip: vis.figure ? vis.figure.director.chosen : null,
        placeholder: vis.figure === null,
        x: vis.x,
        y: vis.y,
        sx: s.x,
        sy: s.y,
        onScreen: s.visible && s.x > 0 && s.y > 0 && s.x < this.width && s.y < this.height,
      });
    }
    return { figures: out, frame: { ...this.units.figureFrame }, library: this.figures?.report() ?? null, audio: this.audio?.report() ?? null };
  }

  /**
   * For the readability measurement of the look scripts: the signed walk distance (metres, negative on walkable
   * ground, clamped to the field's range) under every `step`-th screen pixel, row by row; null where no ground is hit;
   * and where the showcase figures stand on screen (they are not entities).
   */
  debugWalkGrid(step: number): { cols: number; rows: number; step: number; distance: (number | null)[]; showcase: { sx: number; sy: number }[] } {
    const walk = this.kitView?.plan.walk ?? null;
    const cols = Math.ceil(this.width / step);
    const rows = Math.ceil(this.height / step);
    const distance: (number | null)[] = [];
    for (let j = 0; j < rows; j++) {
      for (let i = 0; i < cols; i++) {
        const p = this.rig.groundAt(((i + 0.5) * step / this.width) * 2 - 1, 1 - ((j + 0.5) * step / this.height) * 2);
        distance.push(p && walk ? Number(sampleField(walk, p.x, p.y).toFixed(2)) : null);
      }
    }
    const showcase = this.showcase.map((s) => {
      const at = this.rig.toScreen(s.group.position.x, 0.4, s.group.position.z, this.width, this.height);
      return { sx: at.x, sy: at.y };
    });
    return { cols, rows, step, distance, showcase };
  }

  /** What stands on the road this frame, for the road's contact shadows and calm patches. */
  private submitPresence(): void {
    beginPresence();
    if (this.worldDetail !== "low") {
      for (const vis of this.units.visuals.values()) {
        if (!vis.group.visible) continue;
        const kind = vis.e.kind;
        if (kind !== "operative" && kind !== "drone" && kind !== "neutral") continue;
        const p = vis.group.position;
        const ringed = kind === "operative" && vis.team !== "N";
        pushPresence(p.x, p.z, ringed ? RING_RADIUS : Math.max(0.45, vis.e.radius), ringed ? 3 : 1);
      }
      for (const s of this.showcase) {
        if (s.group.visible) pushPresence(s.group.position.x, s.group.position.z, RING_RADIUS, 3);
      }
      const view = this.contactViews.current ?? this.latest;
      for (const s of view?.structures ?? []) {
        if (s.visible && s.status === "up") pushPresence(s.x, s.y, s.radius, 2);
      }
      for (const z of view?.zones ?? []) {
        if (z.kind === "zone" || z.kind === "telegraph" || z.kind === "trap") pushPresence(z.x, z.y, z.radius, 2, true);
      }
    }
    endPresence(this.rig.focusX, this.rig.focusY);
  }

  /**
   * For the smoke run's close-ups, fight shots and benchmark: the camera at a point and distance (the game keeps 20
   * to 29 m), or gliding towards the point (`glide`), or back to the player (null).
   */
  debugCamera(x: number | null, y: number, distance: number | null, glide = false): void {
    this.locked = false;
    if (x === null) {
      this.debugFocus = null;
      this.rig.debugDistance(null);
      return;
    }
    if (glide) {
      this.debugFocus = { x, y };
    } else {
      this.debugFocus = null;
      this.rig.jumpTo(x, y);
    }
    if (distance !== null || !glide) this.rig.debugDistance(distance);
  }

  /** Look pass: the same frame with and without the material layer. */
  debugMaterials(on: boolean): void {
    setMaterialLayer(on);
  }

  /** Look pass: the same frame with and without the cast, contact and form shadows of the shadow pass. */
  debugShadows(on: boolean): void {
    setCelShadows(on);
  }

  /** Look pass: the camera comparison (pitch in degrees, vertical field of view, distance); null restores the game camera. */
  debugPose(pitch: number | null, fov = 40, distance: number | null = null): void {
    this.rig.debugPose(pitch, fov, distance);
  }

  /**
   * For the smoke run: a row of figures that are not seats (`ids`, alternating teams A and B unless `team` is given),
   * standing at x, y and cycling through their clips (`cycle`), or standing idle. Used for the close-up of every figure
   * (a 4v4 match has eight of the ten) and for the benchmark with ten figures in view. Without figures (the setting
   * off) the row is made of placeholder bodies. Null removes the row.
   */
  debugShowcase(ids: string[] | null, x = 0, y = 0, spacing = 1.6, cycle = false, team: "A" | "B" | null = null, placeholders = false): number {
    for (const s of this.showcase) {
      this.scene.remove(s.group);
      s.figure?.dispose();
    }
    this.showcase.length = 0;
    if (!ids) return 0;
    ids.forEach((id, i) => {
      const t = team ?? (i % 2 === 0 ? "A" : "B");
      this.addShowcase(id, x + (i - (ids.length - 1) / 2) * spacing, y, t, cycle, placeholders, i * 0.7, 0.35);
    });
    return this.showcase.length;
  }

  private addShowcase(id: string, x: number, y: number, t: "A" | "B", cycle: boolean, placeholders: boolean, phase: number, yaw: number): void {
    const group = new THREE.Group();
    group.position.set(x, 0, y);
    const figure = placeholders ? null : (this.figures?.create(id, TEAM_COLOR[t]) ?? null);
    if (figure) group.add(figure.object);
    else group.add(new THREE.Mesh(new THREE.CapsuleGeometry(0.42, 1.0, 6, 14).translate(0, 0.92, 0), new THREE.MeshLambertMaterial({ color: TEAM_COLOR[t], emissive: new THREE.Color(TEAM_COLOR[t]).multiplyScalar(0.25) })));
    const ring = new THREE.Mesh(new THREE.PlaneGeometry(2.2, 2.2).rotateX(-Math.PI / 2), teamRingMaterial(TEAM_COLOR[t], false));
    ring.position.y = RING_ELEVATION;
    ring.renderOrder = 2;
    group.add(ring);
    group.rotation.y = yaw;
    this.scene.add(group);
    this.showcase.push({ group, figure, phase, cycle, yaw });
  }

  /** Poses the showcase row (debugShowcase): idle, or a loop of run, attack, cast and idle, offset per figure. */
  private updateShowcase(time: number, seconds: number): void {
    for (const s of this.showcase) {
      if (!s.figure) {
        if (s.cycle) s.group.rotation.y = time * 0.8 + s.phase;
        continue;
      }
      const t = time + s.phase;
      let speed = 0;
      if (s.cycle) {
        const k = Math.floor(t / 1.6) % 4;
        const fresh = Math.floor((t - seconds) / 1.6) !== Math.floor(t / 1.6);
        if (k === 0) speed = 5;
        if (fresh && k === 1) s.figure.director.attack(time, "attack_ranged");
        if (fresh && k === 2) s.figure.director.cast(time, k % 2 === 0 ? "cast_point" : "cast_line", 0.15);
        s.group.rotation.y = 0.5 * Math.sin(t * 0.7);
      } else {
        s.group.rotation.y = s.yaw;
      }
      s.figure.setDetail(this.units.figureNear);
      s.figure.update(time, seconds, { alive: true, speed, stunned: false, channel: null, victory: false });
    }
  }

  // -------------------------------------------------------------------------------------------------------------
  // The world (kit map, structures, Drones and neutrals, objectives)

  /** Render target the main scene draws into; shader variants depend on its colour space. */
  private mainCompileTarget(): THREE.WebGLRenderTarget | null {
    return this.bloom && this.world !== null && !this.graybox ? this.bloom.renderTarget : null;
  }

  /** Precompiles scene, post-process, road-streak, and bar shaders against their real targets during boot. */
  private precompileMatch(): void {
    compileWithTarget(this.renderer, this.scene, this.rig.camera, this.mainCompileTarget());
    this.bloom?.precompile(this.renderer);
    this.streetOptics?.precompile(this.renderer);
    this.bars.precompile(this.renderer, this.rig.camera);
  }

  /** Later props use the placement plan and paint already under the player's feet. */
  private updateWorld(): void {
    this.worldDirty = false;
    const world = this.world;
    if (!world || this.worldSettled) return;
    const map = this.match.map;
    const lib = world.kit(map);
    this.worldSettled = lib !== null;
    if (this.kitView) {
      this.kitView.complete(lib ?? world.partialKit(map));
      compileWithTarget(this.renderer, this.kitView.group, this.rig.camera, this.mainCompileTarget(), this.scene);
      return;
    }
    const view = buildWorldView(map, lib ?? openingKit(), {
      streaming: !lib,
      outlines: this.outlinesOn,
      detail: this.worldDetail,
      objectiveRadius: { relay: this.match.balance.objectives.relay?.radius ?? 1.5, wrecker: this.match.balance.objectives.wrecker?.neutral?.radius ?? 2 },
    });
    if (!view) {
      console.warn("World kit incomplete; keeping the graybox map");
      return;
    }
    this.kitView = view;
    this.scene.add(view.group);
    this.applyGraybox();
    compileWithTarget(this.renderer, view.group, this.rig.camera, this.mainCompileTarget(), this.scene);
  }

  private applyGraybox(): void {
    const kit = this.kitView !== null && !this.graybox;
    this.mapView.group.visible = !kit;
    if (this.kitView) this.kitView.group.visible = kit;
    this.units.graybox = this.graybox;
    this.structures.graybox = this.graybox;
    // The objective layer stays in both: in the graybox the pickups are placeholders (units.ts), the rings and
    // labels are the same.
  }

  /** Seconds between two attacks of a Drone or neutral (balance), 0 if not known. */
  private unitPeriod(e: EntityView): number {
    const b = this.match.balance;
    type Attacking = { attack: { attacksPerSecond: number } } | undefined;
    let data: Attacking;
    // The Wrecker: the neutral machine in its pit, its mech as a Drone of the team that took it.
    if (e.subtype === "wrecker") data = e.kind === "drone" ? b.objectives.wrecker?.mech : b.objectives.wrecker?.neutral;
    else data = e.kind === "drone" ? b.drones.types[e.subtype as "melee"] : (b.camps.types as Record<string, Attacking>)[e.subtype];
    const aps = data?.attack.attacksPerSecond ?? 0;
    return aps > 0 ? 1 / aps : 0;
  }

  /** Pickups, buffs, Sensors, camps, the Relay, the Wrecker and its mech from the view at render time. */
  private updateObjectives(view: PlayerView, shown: PlayerView, renderTick: number, seconds: number, w: number, h: number): void {
    const state = worldStateFromView(shown, this.match.map, this.campMemory, this.objRules, (x, y) => this.fog.at(x, y) > 0.5);
    this.lastWorldState = state;
    this.objectiveLayer.update({
      state,
      pos: (id) => this.lastPos.get(id) ?? null,
      seconds,
      tick: renderTick,
      rules: this.objRules,
      myTeam: view.team,
      selfId: view.self.id,
      screen: (x, hh, y) => {
        const p = this.rig.toScreen(x,hh,y,w,h);
        if (p.visible) {
          const dy = attachedPlate(p.x, p.y, 85, 32, 5, h, 16, this.plateBounds,
            this.hud.transients.fixedBounds.length, false);
          if (dy === null) p.visible = false;
          else p.y += dy;
        }
        return p;
      },
      tokens: this.world !== null && !this.graybox,
    });
    // The own buffs, the Relay's income and OVERCLOCK on the bar come from the newest view (own numbers).
    this.hud.objectives(view, this.objRules);
    const oc = view.self.alive ? view.self.buffs.find((b) => b.name === "OVERCLOCK") : undefined;
    this.bar.setOverclock(oc ? oc.ticksLeft / this.match.tickRate : null, this.objRules.overclock);
  }

  /** A public objective event at render time: the banner, a ping on the minimap, the interface sound. */
  private announceObjective(a: Announcement, tick: number): void {
    this.hud.announce(a.text, a.team);
    this.minimap.ping(a.at.x, a.at.y, a.team);
    for (const s of a.sounds) {
      const delay = s.id === "obj_wrecker_own" || s.id === "obj_wrecker_enemy" ? 1.72 : undefined;
      this.audio?.play(delay ? { ...s, delay } : s);
    }
    this.announced.push({ tick, text: a.text, team: a.team });
    if (this.announced.length > 40) this.announced.shift();
  }

  /**
   * See-through holes: every drawn unit and shot that a structure (or a wall just south of it) may stand in front
   * of, as a screen circle and its depth. The Core also needs the animated bodies for its silhouette cutaway.
   */
  private updateHoles(w: number, h: number): void {
    this.coreOcclusion.reset();
    const holes = worldUniforms.holes.value;
    const holeColors = worldUniforms.holeColors.value;
    let n = 0;
    if (this.graybox) {
      worldUniforms.holeCount.value = 0;
      return;
    }
    const cam = this.rig.camera;
    const pr = this.renderer.getPixelRatio();
    const walk = this.kitView?.plan.walk ?? null;
    const cand: { x: number; y: number; h: number; r: number; bodyRadius: number; pri: number; color: number; opFlag: number; maskedBody?: THREE.Object3D }[] = [];
    const selfId = this.latest?.self.id ?? -1;
    const consider = (x: number, y: number, kind: string, tall: number, pri: number, color: number, bodyRadius: number, body?: THREE.Object3D): void => {
      // Every visible Operative (local player, allies, and enemies) gets a generous smooth cutaway window
      // for foreground roofs and a clean tinted X-ray silhouette behind Core, Relay, Nodes, and Wrecker.
      const rad = kind === "operative" ? (pri === 0 ? 1.95 : 1.72) : kind === "projectile" ? 0.65 : 1.05;
      let near = kind === "operative";
      let maskedBody: THREE.Object3D | undefined = kind === "operative" ? body : undefined;
      if (!near) {
        for (const s of this.structures.visuals) {
          const dy = s.y - y;
          if (Math.abs(s.x - x) < 7 && dy > -1.5 && dy < 14) {
            near = true;
            break;
          }
        }
      }
      if (!near && walk && kind !== "projectile" && foregroundBank(walk, x, y, cam.position.x, cam.position.z, 3.8)) {
        near = true;
      }
      const opFlag = pri === 0 ? 1.0 : kind === "operative" ? 0.5 : 0.0;
      if (near) cand.push({ x, y, h: tall, r: rad, bodyRadius, pri, color, opFlag, maskedBody });
    };
    let dynCount = 0;
    const pushDyn = (minX: number, minY: number, minZ: number, maxX: number, maxY: number, maxZ: number): void => {
      let slot = this.dynOccluders[dynCount];
      if (!slot) {
        slot = { minX, minY, minZ, maxX, maxY, maxZ };
        this.dynOccluders.push(slot);
      } else {
        slot.minX = minX; slot.minY = minY; slot.minZ = minZ;
        slot.maxX = maxX; slot.maxY = maxY; slot.maxZ = maxZ;
      }
      dynCount++;
    };
    for (const s of this.structures.visuals) {
      if (!s.group.visible) continue;
      if (!s.model?.object.visible && !s.opening?.visible && !s.placeholder.visible) continue;
      const st = this.match.balance.structures[s.kind as "outer" | "middle" | "gate" | "core"];
      const sr = (st?.radius ?? 2.2) * 1.65 + 0.8;
      pushDyn(s.x - sr, 0, s.y - sr, s.x + sr, s.barHeight + 2.0, s.y + sr);
    }
    for (const v of this.units.visuals.values()) {
      const kind = v.e.kind;
      if (kind === "pickup") continue;
      if (!v.group.visible) continue;
      if (v.e.subtype === "wrecker" || v.e.subtype === "mech" || v.e.subtype === "relay") {
        const ur = v.e.radius + 1.6;
        pushDyn(v.x - ur, 0, v.y - ur, v.x + ur, 5.5, v.y + ur);
      }
      const tall = kind === "operative" ? 0.88 : kind === "projectile" ? v.group.position.y : 0.55;
      consider(v.x, v.y, kind, tall, v.e.id === selfId ? 0 : kind === "operative" ? 1 : kind === "projectile" ? 3 : 2,
        TEAM_COLOR[v.team], v.e.radius, kind === "operative" && v.body.visible ? v.body : undefined);
    }
    // The smoke run's extra figures count like Operatives.
    for (const s of this.showcase) consider(s.group.position.x, s.group.position.z, "operative", 0.88, 1, TEAM_COLOR.A, 0.55, s.group.visible ? s.figure?.object : undefined);
    cand.sort((a, b) => a.pri - b.pri || Math.hypot(a.x - this.rig.focusX, a.y - this.rig.focusY) - Math.hypot(b.x - this.rig.focusX, b.y - this.rig.focusY));
    const p = this.holeP;
    const q = this.holeQ;
    const tc = this.holeColor;
    const occluders = this.worldSettled && this.kitView ? this.kitView.occluders : null;
    if (occluders) this.holeViewProj.multiplyMatrices(cam.projectionMatrix, cam.matrixWorldInverse);
    const bufW = w * pr;
    const bufH = h * pr;
    const haloPx = Math.ceil(2 * pr) + 8;
    let box0 = Infinity;
    let box1 = Infinity;
    let box2 = -Infinity;
    let box3 = -Infinity;
    for (const c of cand) {
      if (n >= MAX_HOLES) break;
      p.set(c.x, c.h, c.y);
      // Measure cutaway depth near ankle height for Operatives so low south parapet walls in front of feet/rings fade cleanly.
      q.set(c.x, c.opFlag > 0 ? 0.22 : c.h, c.y).applyMatrix4(cam.matrixWorldInverse);
      const depth = -q.z;
      if (depth <= 0) continue;
      p.project(cam);
      if (Math.abs(p.x) > 1.2 || Math.abs(p.y) > 1.2) continue;
      // Radius: the projected size of `r` metres at that depth.
      const px = ((p.x + 1) / 2) * bufW;
      const py = ((p.y + 1) / 2) * bufH;
      const rpx = ((c.r / (depth * Math.tan(((cam.fov / 2) * Math.PI) / 180))) * bufH) / 2;
      if (
        c.maskedBody && worldUniforms.holesOn.value
        && (!occluders || occluders.isPotentiallyOccluded(
          c.x, c.y, c.bodyRadius, cam.position.x, cam.position.y, cam.position.z,
          cam.matrixWorldInverse, this.holeViewProj, bufW, bufH, haloPx, this.dynOccluders, dynCount, walk,
        ))
      ) {
        this.coreOcclusion.add(c.maskedBody, n, px, py, rpx);
      }
      holes[n].set(px, py, rpx, depth);
      tc.setHex(c.color);
      holeColors[n].set(tc.r, tc.g, tc.b, c.opFlag);
      const padX = rpx * 2.8;
      const padY = rpx * 3.0;
      if (px - padX < box0) box0 = px - padX;
      if (py - padY < box1) box1 = py - padY;
      if (px + padX > box2) box2 = px + padX;
      if (py + padY > box3) box3 = py + padY;
      n++;
    }
    worldUniforms.holeCount.value = n;
    worldUniforms.holeBox.value.set(box0, box1, box2, box3);
  }

  /** For the smoke run: the world as drawn (kit, loading, structure states, draws) and the light in use. */
  worldDebug(): Record<string, unknown> {
    const info = this.renderer.info;
    return {
      kit: this.worldSettled && this.kitView ? { ...this.kitView.stats } : null,
      graybox: this.graybox,
      library: this.world?.report() ?? null,
      glb: { ...glbStats, failed: glbStats.failed.slice() },
      structures: this.structures.states(),
      unitModels: { ...this.unitModels.frame, draws: this.unitModels.draws },
      render: { calls: info.render.calls, triangles: info.render.triangles, geometries: info.memory.geometries, textures: info.memory.textures },
      camps: this.lastWorldState?.camps.map((c) => ({ id: c.id, phase: c.phase, members: c.members, respawnTick: c.respawnTick })) ?? [],
      pickups: this.lastWorldState?.pickups.length ?? 0,
      light: worldLight(),
      holes: worldUniforms.holeCount.value,
    };
  }

  /**
   * For the smoke run's objectives phase: the objectives as the client reads and draws them (world state, layer,
   * HUD, announcements, fog), and where things are on the screen. Read-only.
   */
  objectivesDebug(): Record<string, unknown> {
    const s = this.lastWorldState;
    const v = this.latest;
    const screen = (x: number, y: number, h = 0.4): { sx: number; sy: number; onScreen: boolean } => {
      const p = this.rig.toScreen(x, h, y, this.width, this.height);
      return { sx: p.x, sy: p.y, onScreen: p.visible && p.x > 0 && p.y > 0 && p.x < this.width && p.y < this.height };
    };
    return {
      tick: v?.tick ?? 0,
      renderTick: this.renderTick,
      team: this.match.team,
      self: v ? { id: v.self.id, x: this.predictor.visualX, y: this.predictor.visualY, alive: v.self.alive, inCover: v.self.inCover, buffs: v.self.buffs, integrity: v.self.integrity, order: v.self.order, targetId: v.self.targetId } : null,
      state: s,
      drawn: this.objectiveLayer.report(),
      hud: this.hud.objectivesReport(),
      bar: this.bar.overclockReport(),
      fog: { relayOpen: this.fog.relayOpen, sources: this.fog.sources },
      announced: this.announced.slice(),
      sensors: (s?.sensors ?? []).map((x) => ({ ...x, ...screen(x.x, x.y, 1.4), drawn: this.units.visuals.has(x.id) })),
      pickups: (s?.pickups ?? []).map((p) => ({ ...p, ...screen(p.x, p.y) })),
      mechs: (s?.mechs ?? []).map((m) => ({ ...m, ...screen(m.x, m.y, 1.5), drawn: this.units.visuals.get(m.id)?.key ?? null })),
      wrecker: s?.wrecker ? { ...s.wrecker, ...screen(s.wrecker.seen?.x ?? s.wrecker.x, s.wrecker.seen?.y ?? s.wrecker.y, 1.5) } : null,
      relay: s?.relay ? { ...s.relay, ...screen(s.relay.x, s.relay.y, 2) } : null,
      biteSources: [...this.units.biteSources],
      structures: (v?.structures ?? []).map((x) => ({ id: x.id, mapId: x.mapId, team: x.team, kind: x.kind, x: x.x, y: x.y, status: x.status })),
    };
  }

  /** For the smoke run: the objective marks the minimap drew last. */
  minimapMarks(): readonly unknown[] {
    return this.minimap.lastMarks;
  }

  /** For the smoke run's before/after: the graybox of M2 (map, Drones, structures) or the world; figures stay. */
  debugWorld(on: boolean): void {
    this.graybox = !on;
    this.applyGraybox();
  }

  /** For the smoke run's cost profile: the kit map, the structure models and the unit models one by one. */
  debugWorldParts(kit: boolean, structures: boolean, units: boolean): void {
    this.graybox = false;
    this.applyGraybox();
    this.mapView.group.visible = !kit || !this.kitView;
    if (this.kitView) this.kitView.group.visible = kit;
    this.structures.graybox = !structures;
    this.units.graybox = !units;
  }

  /** For the smoke run: the brightness setting (worldLight.ts). */
  debugLight(_name?: string): void {
    // There is one light setting since the look pass (decision 82); the hook stays for the smoke run's world phase,
    // whose light pair now shows the same frame twice.
    setWorldLight();
  }

  /** For the smoke run: measure the GPU time of every render call (where the browser offers the timer query). */
  debugGpuTimer(on: boolean): boolean {
    if (!on) {
      this.gpuTimer = null;
      return false;
    }
    const gl = this.renderer.getContext() as WebGL2RenderingContext;
    const ext = gl.getExtension("EXT_disjoint_timer_query_webgl2") as { TIME_ELAPSED_EXT: number } | null;
    if (!ext) return false;
    this.gpuTimer = { ext, free: [], open: [] };
    return true;
  }

  private beginGpuTimer(): boolean {
    const t = this.gpuTimer;
    if (!t) return false;
    const gl = this.renderer.getContext() as WebGL2RenderingContext;
    // Results of earlier frames.
    while (t.open.length > 0 && gl.getQueryParameter(t.open[0], gl.QUERY_RESULT_AVAILABLE)) {
      const q = t.open.shift() as WebGLQuery;
      this.perf.gpuMs += (gl.getQueryParameter(q, gl.QUERY_RESULT) as number) / 1e6;
      this.perf.gpuFrames++;
      t.free.push(q);
    }
    if (t.open.length > 8) return false;
    const q = t.free.pop() ?? gl.createQuery();
    if (!q) return false;
    gl.beginQuery(t.ext.TIME_ELAPSED_EXT, q);
    t.open.push(q);
    return true;
  }

  /** For the smoke run: the see-through holes on or off. */
  debugHoles(on: boolean): void {
    worldUniforms.holesOn.value = on ? 1 : 0;
  }

  /** For the smoke run: where the kit put the base's shop, the re-entry cradles, the camps' pads and tells. */
  worldPlaces(): { part: string; x: number; y: number }[] {
    const keep = new Set(["shop_mark", "shop_terminal", "respawn_cradle", "camp_pad", "relay_plinth", "camp_dock", "camp_disc_rack", "camp_scrap_heap", "camp_vendor_niche"]);
    return (this.kitView?.plan.placements ?? []).filter((p) => keep.has(p.part)).map((p) => ({ part: p.part, x: Number(p.x.toFixed(2)), y: Number(p.y.toFixed(2)) }));
  }

  /** For the smoke run: enemy and own structures and the neutrals that fight right now (camp with a jungler). */
  worldFights(): { neutrals: { x: number; y: number; subtype: string; target: number | null }[]; structures: { mapId: string; kind: string; team: string; x: number; y: number; status: string; vulnerable: boolean; integrity: number | null; target: number | null }[] } {
    const v = this.latest;
    return {
      neutrals: (v?.entities ?? []).filter((e) => e.kind === "neutral" && !e.inert).map((e) => ({ x: e.x, y: e.y, subtype: e.subtype, target: e.targetId })),
      structures: (v?.structures ?? []).map((s) => ({ mapId: s.mapId, kind: s.kind, team: s.team, x: s.x, y: s.y, status: s.status, vulnerable: s.vulnerable, integrity: s.integrity, target: s.targetId })),
    };
  }

  /** For the smoke run: figures that are not seats at given places (in front of and behind the Core), or none. */
  debugFigures(list: { id: string; x: number; y: number; team: "A" | "B"; yaw?: number }[] | null): number {
    this.debugShowcase(null);
    if (!list) return 0;
    for (const f of list) this.addShowcase(f.id, f.x, f.y, f.team, false, false, this.showcase.length * 0.7, f.yaw ?? 0.35);
    return this.showcase.length;
  }

  // -------------------------------------------------------------------------------------------------------------
  // Figures and sound (M6)

  /** A unit's figure state this frame. The own Operative's channel comes from the prediction (in the present). */
  private figureState(e: EntityView, speed: number): FigureState {
    const v = this.latest;
    const own = v !== null && e.id === v.self.id;
    let channel: FigureState["channel"] = own ? this.ownChannel() : null;
    if (channel === null && v !== null) channel = channelLook(this.book, v, e);
    const up = this.uplinkByUnit.get(e.id);
    if (up && channel === null) channel = "uplink";
    return {
      alive: true,
      speed,
      stunned: e.effects.some((f) => f.kind === "stun" || f.kind === "airborne"),
      channel,
      uplinkProgress: up ? up.progress : 0,
      uplinkAnticipation: up ? up.anticipation : 0,
      victory: v !== null && v.winner === e.team,
    };
  }

  /** Syncs active Uplink channels, breaks, departures, and base-pad arrivals from rules timings. */
  private syncUplinks(
    nowSec: number,
    view: PlayerView,
    shown: PlayerView,
    states: readonly EntityState[],
    renderTick: number,
    est: number,
  ): void {
    const tickRate = this.match.tickRate;
    const samples = this.uplinkSamples;
    samples.length = 0;

    // 1. Own Operative: combine immediate cast prediction with server remaining ticks so timings come straight from the rules.
    let ownChanneling = false;
    let ownBroken = this.ownUplinkBroken;
    let ownTotal = 0;
    let ownRem = 0;
    this.ownUplinkBroken = false;
    const channelView = this.timeline.at(renderTick)?.a ?? shown;
    const selfCasting = channelView.tick < this.ownUplinkCutTick ? null : channelView.self.casting;
    const selfServerInfo = selfCasting?.kind === "channel" ? this.ownProgram(view, selfCasting.program) : null;
    const selfServerRecall = selfServerInfo?.recall === true;

    for (const c of this.castPred.casts) {
      if (!c.info.recall || c.channel <= 0 || c.state === "takenBack") continue;
      const from = c.t0 + c.windup;
      const end = from + c.channel;
      if (c.cutAt !== null) {
        if (est >= from && est < c.cutAt + 6) ownBroken = true;
        continue;
      }
      // Allow brief lead grace past predicted end while waiting for the authoritative teleport view.
      if (est >= from && est < end + 12) {
        ownChanneling = true;
        ownTotal = c.channel / tickRate;
        if (selfServerRecall && selfCasting && selfCasting.program === c.program) {
          const drift = Math.max(0, est - view.tick);
          ownRem = Math.max(0, (selfCasting.ticksLeft - drift) / tickRate);
        } else {
          ownRem = Math.max(0, (end - est) / tickRate);
        }
        break;
      }
    }
    // Fallback for unpredicted own Uplink (e.g. from a script or reconnect).
    if (ownBroken) ownChanneling = false;
    if (!ownChanneling && !ownBroken && selfServerRecall && selfCasting) {
      ownChanneling = true;
      ownTotal = channelDurationSeconds(selfServerInfo);
      const drift = Math.max(0, est - view.tick);
      ownRem = Math.max(0, (selfCasting.ticksLeft - drift) / tickRate);
    }
    // If own Operative already arrived in base on a teleport, close the channel cleanly so UplinkTracker emits depart + arrive!
    if (ownChanneling && this.uplinkByUnit.has(view.self.id)) {
      const prev = this.uplinkByUnit.get(view.self.id)!;
      if (Math.hypot(this.predictor.visualX - prev.x, this.predictor.visualY - prev.y) > 8) {
        ownChanneling = false;
      }
    }
    samples.push({
      id: view.self.id,
      figureId: this.figureIdOfEntity(view.self.id),
      teamColor: TEAM_COLOR[view.team],
      enemy: false,
      own: true,
      alive: view.self.alive,
      x: this.predictor.visualX,
      y: this.predictor.visualY,
      channeling: ownChanneling,
      broken: ownBroken,
      totalSeconds: ownTotal,
      remainingSeconds: ownRem,
    });

    // 2. Visible allies and enemies at render time (fog-safe: only entities present in `states`).
    const elapsedSinceShown = Math.max(0, renderTick - shown.tick);
    for (const s of states) {
      const e = s.e;
      if (e.kind !== "operative" || e.id === view.self.id || this.hidden.has(e.id)) continue;
      const isUplink = channelLook(this.book, view, e) === "uplink";
      let total = 0;
      let rem = 0;
      if (isUplink && e.casting) {
        const info = this.infoOf(e.seat, e.casting.program);
        total = channelDurationSeconds(info);
        rem = Math.max(0, (e.casting.ticksLeft - elapsedSinceShown) / tickRate);
      }
      samples.push({
        id: e.id,
        figureId: this.figureIdOfEntity(e.id),
        teamColor: TEAM_COLOR[e.team],
        enemy: e.team !== view.team,
        own: false,
        alive: true,
        x: s.x,
        y: s.y,
        channeling: isUplink,
        totalSeconds: total,
        remainingSeconds: rem,
      });
    }

    const transitions = this.uplinkTracker.update(nowSec, samples);
    this.uplinkByUnit.clear();
    for (const ch of this.uplinkTracker.channels) {
      if (ch.active) this.uplinkByUnit.set(ch.unitId, ch);
    }
    for (const tr of transitions) {
      if (tr.kind === "arrive") {
        this.units.uplinkArrive(tr.unitId);
      }
      if (heroFxKitOf(tr.figureId) && tr.own && (tr.kind === "depart" || tr.kind === "arrive") && this.settings.screenShake && !this.combat.reduced) {
        this.rig.kick(performance.now(), 0, 1, 3.8, 120, 0);
      }
    }
    this.sudoFx.syncUplink(nowSec, this.uplinkTracker.channels, transitions, (uid, bone, out) => this.units.boneWorld(uid, bone, out));
    this.matchAudio?.syncUplink(this.uplinkTracker.channels, transitions);
  }

  /** Pulses each channelling Operative's signature device bone without obscuring the silhouette. */
  private pulseUplinkAccents(): void {
    for (const ch of this.uplinkTracker.channels) {
      if (!ch.active) continue;
      const fig = ch.figureId;
      const level = 0.28 + 0.54 * ch.progress;
      const scale = 0.40 + 0.24 * ch.progress + 0.14 * ch.anticipation;
      if (fig === "sudo") {
        if (this.units.boneWorld(ch.unitId, "spring_tail_end", this.fxTmp)) {
          this.vfx.chargePulse(this.fxTmp.x, this.fxTmp.y, this.fxTmp.z, ch.teamColor, scale * 1.1, level);
        }
      } else if (fig === "afk") {
        if (this.units.boneWorld(ch.unitId, "socket_muzzle", this.fxTmp)) {
          this.vfx.chargePulse(this.fxTmp.x, this.fxTmp.y, this.fxTmp.z, ch.teamColor, scale * 0.9, level);
        }
        if (this.units.boneWorld(ch.unitId, "socket_screen", this.fxSec)) {
          this.vfx.chargePulse(this.fxSec.x, this.fxSec.y, this.fxSec.z, ch.teamColor, scale * 0.85, level);
        }
      } else if (fig === "mvp") {
        if (this.units.boneWorld(ch.unitId, "windup_key", this.fxTmp)) {
          this.vfx.chargePulse(this.fxTmp.x, this.fxTmp.y, this.fxTmp.z, 0xffd34d, scale, level);
        }
      } else {
        const profile = figureFxOf(fig);
        if (profile && this.units.boneWorld(ch.unitId, profile.muzzle.bone, this.fxTmp, profile.muzzle.localOffset)) {
          this.vfx.chargePulse(this.fxTmp.x, this.fxTmp.y, this.fxTmp.z, ch.teamColor, scale * 0.85, level);
        }
      }
    }
  }

  private ownChannel(): FigureState["channel"] {
    const est = this.estNow();
    for (const c of this.castPred.casts) {
      if (c.state === "takenBack" || c.channel <= 0) continue;
      const from = c.t0 + c.windup;
      const to = c.cutAt ?? from + c.channel;
      if (est >= from && est < to) return c.info.recall ? "uplink" : "channel";
    }
    return null;
  }

  /** The Program a seat holds under an id: from its public build, or the innate Uplink every seat holds. */
  private infoOf(seat: number, program: string | null): ProgramInfo | null {
    if (program === null || seat < 0) return null;
    return this.book.held(this.latest?.players[seat]?.build.programs, program);
  }

  private seatOf(id: number | null): number {
    if (id === null) return -1;
    return this.latest?.entities.find((e) => e.id === id)?.seat ?? -1;
  }

  private operativeDown(id: number, x: number, y: number, color: number, now: number): void {
    const shoulder = this.units.figureOf(id)?.object.getObjectByName("rightShoulder");
    this.vfx.operativeDeath(x, y, color, shoulder);
    if (heroFxKitOf(this.figureIdOfEntity(id))) {
      this.sudoFx.onDeath(this.figureIdOfEntity(id), now / 1000, x, y, color);
      if (id === this.latest?.self.id && this.settings.screenShake && !this.combat.reduced) {
        this.rig.kick(now, 0, 1, 5.8, 180, 0);
      }
    }
    this.units.kill(id, now / 1000);
  }

  private isOperative(id: number): boolean {
    if (id === this.latest?.self.id) return true;
    const kind = this.statesNow.get(id)?.e.kind ?? this.latest?.entities.find((x) => x.id === id)?.kind;
    return kind === undefined ? this.latest?.players.some(player => player.entityId === id) === true : kind === "operative";
  }

  /** The cast clip of a cast seen at render time (other Operatives, and own casts the prediction did not show). */
  private castClip(ev: Extract<ViewEvent, { type: "cast" }>): void {
    const info = this.infoOf(this.seatOf(ev.caster), ev.program);
    if (info?.recall) return;
    const clip = info ? castClipFor(info.shape.kind, info.aim) : castClipFor("", ev.aim);
    this.units.castStart(ev.caster, clip, ev.windup / this.match.tickRate);
    const a = this.lastPos.get(ev.caster);
    if (a && !directStrike(info)) {
      const kind = info ? castKindOf(info.shape.kind, info.aim) : castKindOf("", ev.aim);
      const col = TEAM_COLOR[(a.team as "A" | "B" | "N") ?? "N"];
      this.triggerFigureCastFx(ev.caster, kind, a.x, a.y, ev.x - a.x, ev.y - a.y, col, performance.now() / 1000);
      if (info && heroFxKitOf(this.figureIdOfEntity(ev.caster))) {
        this.triggerSudoCast(ev.caster, info, 0, -1, a.x, a.y, ev.x, ev.y, ev.target, col, performance.now(), false);
      }
    } else if (a && info && heroFxKitOf(this.figureIdOfEntity(ev.caster))) {
      const col = TEAM_COLOR[(a.team as "A" | "B" | "N") ?? "N"];
      this.triggerSudoCast(ev.caster, info, 0, -1, a.x, a.y, ev.x, ev.y, ev.target, col, performance.now(), false);
    }
  }

  private readonly figureSpotList: { x: number; z: number; ring: number }[] = [];

  /** Ground positions and team-ring radii of the Operatives in view; kit effects thin out over them. */
  private figureSpots(): readonly { x: number; z: number; ring: number }[] {
    let n = 0;
    for (const vis of this.units.visuals.values()) {
      if (vis.e.kind !== "operative" || !vis.group.visible) continue;
      const spot = (this.figureSpotList[n] ??= { x: 0, z: 0, ring: 0.6 });
      spot.x = vis.group.position.x;
      spot.z = vis.group.position.z;
      spot.ring = vis.e.radius + 0.25;
      n++;
    }
    this.figureSpotList.length = n;
    return this.figureSpotList;
  }

  private figureIdOfEntity(id: number | null): string | null {
    if (id === null) return null;
    const direct = this.units.figureIdOf(id);
    if (direct) return direct;
    const seat = this.seatOf(id);
    return seat >= 0 ? (this.match.roster[seat]?.figure ?? null) : null;
  }

  private releaseAttack(ev: Extract<ViewEvent, {type:"attack"}>, now: number): void {
    const a = this.lastPos.get(ev.attacker);
    const t = ev.target === null ? undefined : this.lastPos.get(ev.target);
    if (!a || a.subtype === "wrecker") return;
    const color = TEAM_COLOR[a.team];
    const dx = t ? t.x - a.x : 0;
    const dy = t ? t.y - a.y : 1;
    const l = Math.hypot(dx, dy) || 1;
    const muzzle = a.kind === "structure" ? this.structures.muzzleOf(ev.attacker) : null;
    const melee = t !== undefined && l - a.radius - t.radius <= 1.2;
    const figId = muzzle ? null : this.figureIdOfEntity(ev.attacker);
    if (muzzle) this.vfx.muzzle(muzzle.x, muzzle.y, muzzle.z, t ? t.x - muzzle.x : dx, t ? t.y - muzzle.z : dy, color, 1.7, 0.9 - muzzle.y);
    else if (figId) {
      const secPos = this.muzzleOfOperative(ev.attacker, figId, a.x, a.y, dx, dy, this.fxTmp);
      const combo = this.units.figureOf(ev.attacker)?.director.lastAttackVariant ?? 0;
      if (melee) this.figureFx.startAttackTrail(now / 1000, ev.attacker, figId, "melee", color, a.x, a.y, dx, dy, { x: this.fxTmp.x, h: this.fxTmp.y, y: this.fxTmp.z }, combo);
      if (!heroFxKitOf(figId)) this.vfx.figureMuzzle(figId, this.fxTmp.x, this.fxTmp.y, this.fxTmp.z, dx, dy, color, secPos);
      if (heroFxKitOf(figId)) {
        if (melee) this.sudoFx.onBasicMeleeRelease(figId, now / 1000, ev.attacker, a.x, a.y, dx, dy, color, combo);
        else this.sudoFx.onBasicRangedRelease(figId, now / 1000, ev.attacker, a.x, a.y, this.fxTmp.x, this.fxTmp.y, this.fxTmp.z, dx, dy, color, combo);
      }
      const targetSnap = t && ev.target !== null ? { id: ev.target, x: t.x, h: t.radius > 1 ? 2.2 : this.isOperative(ev.target) ? 1.15 : 0.6, y: t.y } : null;
      this.figureFx.observeBasicAttack(
        { now: now / 1000, tick: ev.tick, unitId: ev.attacker, figureId: figId, teamColor: color, muzzle: { x: this.fxTmp.x, h: this.fxTmp.y, y: this.fxTmp.z }, primaryTargetId: ev.target },
        targetSnap,
      );
    } else if (!melee) {
      if (!this.units.modelMuzzle(ev.attacker, this.fxTmp)) this.fxTmp.set(a.x + dx/l*a.radius*0.5, a.radius, a.y + dy/l*a.radius*0.5);
      this.vfx.muzzle(this.fxTmp.x, this.fxTmp.y, this.fxTmp.z, dx, dy, color, ev.target === this.latest?.self.id ? 0.72 : 0.40);
    }
  }

  private programBolt(key: object | number, owner: number | null, bolt: ProgramBolt): ProgramBolt {
    return this.programLaunch.bolt(key, bolt, () => {
      if (owner === null) return null;
      const source = this.lastPos.get(owner);
      // A projectile revealed in flight or created at a remote effect starts there.
      if (!source || source.kind !== "operative" || Math.hypot(bolt.x-source.x, bolt.y-source.y) > 2.4) return null;
      if (owner === this.latest?.self.id) this.units.face(owner, source.x + bolt.dx, source.y + bolt.dy, true);
      this.muzzleOfOperative(owner, this.figureIdOfEntity(owner), source.x, source.y, bolt.dx, bolt.dy, this.fxTmp);
      return {x:this.fxTmp.x, h:this.fxTmp.y, y:this.fxTmp.z};
    });
  }

  /** Resolves an Operative's real muzzle bone (plus optional secondary bone) into `out`. */
  private muzzleOfOperative(
    id: number,
    figId: string | null,
    ax: number,
    ay: number,
    dx: number,
    dy: number,
    out: THREE.Vector3,
  ): { x: number; h: number; y: number } | null {
    const profile = figureFxOf(figId);
    const bone = profile?.muzzle.bone ?? "socket_hand_r";
    const offset = profile?.muzzle.localOffset ?? null;
    if (!this.units.boneWorld(id, bone, out, offset)) {
      const l = Math.hypot(dx, dy) || 1;
      out.set(ax + (dx / l) * 0.20, 1.15, ay + (dy / l) * 0.20);
    }
    if (figId === "sudo") {
      const length = Math.hypot(dx, dy) || 1;
      const ux = dx / length;
      const uy = dy / length;
      const fwd = (out.x - ax) * ux + (out.z - ay) * uy;
      if (fwd < 0.15 || out.y < 0.55) {
        out.set(ax + ux * 0.95, 1.28, ay + uy * 0.95);
      }
      out.x += 0.48 * ux;
      out.z += 0.48 * uy;
    }
    if (profile?.muzzle.secondaryBone && this.units.boneWorld(id, profile.muzzle.secondaryBone, this.fxSec)) {
      return { x: this.fxSec.x, h: this.fxSec.y, y: this.fxSec.z };
    }
    return null;
  }

  private triggerSudoCast(
    unitId: number,
    info: ProgramInfo,
    stage: number,
    slot: number,
    ox: number,
    oy: number,
    ax: number,
    ay: number,
    targetId: number | null,
    color: number,
    nowMs: number,
    isOwn: boolean,
    /** Seconds to the release when the caller times the cast itself; it then announces the release with `releaseCast`. */
    heldWindupSec: number | null = null,
  ): void {
    const st = info.stages[stage] ?? info.stages[0];
    const sh = st.shape;
    const castKind = castKindOf(sh.kind, st.aim);
    let radius = 0;
    let angleDeg = 60;
    let length = 0;
    let width = 0.6;
    if (sh.kind === "line") {
      length = sh.length;
      width = sh.width;
    } else if (sh.kind === "cone") {
      radius = sh.range;
      angleDeg = sh.angle;
    } else if (sh.kind === "circle") {
      radius = sh.radius;
    } else if (sh.kind === "nova") {
      radius = sh.radius;
    } else if (sh.kind === "move") {
      length = sh.distance;
    }
    const isUltimate =
      slot === 3 ||
      info.id === "pulse" ||
      info.id === "timestop" ||
      info.id === "refresh" ||
      sh.kind === "nova";
    if (isUltimate) this.sudoUltimatePrograms.add(info.id);
    const figId = this.figureIdOfEntity(unitId);

    this.muzzleOfOperative(unitId, figId, ox, oy, ax - ox, ay - oy, this.fxTmp);
    const sourceRoot = castKind === "move" ? (this.units.figureOf(unitId)?.object ?? null) : null;
    this.sudoFx.onCastStart(figId, nowMs / 1000, {
      unitId,
      castKind,
      ox,
      oy,
      ax,
      ay,
      mx: this.fxTmp.x,
      mh: this.fxTmp.y,
      my: this.fxTmp.z,
      radius,
      angleDeg,
      length,
      width,
      windupSec: Math.max(0.05, heldWindupSec ?? info.castSeconds),
      teamHex: color,
      programId: info.id,
      isUltimate,
      targetId,
      sourceRoot,
    }, heldWindupSec !== null);

    if (isUltimate && isOwn && figId) {
      this.sudoCutIn.trigger(figId, info.name, color, this.settings.ultimateCutIn && !this.combat.reduced);
      if (this.settings.screenShake && !this.combat.reduced) {
        this.rig.ultPulse(nowMs, 1.8, 6.2);
      }
    }
  }

  private triggerFigureCastFx(unitId: number, kind: CastKind, ax: number, ay: number, dx: number, dy: number, color: number, nowSec: number): void {
    const figId = this.figureIdOfEntity(unitId);
    if (!figId) return;
    this.muzzleOfOperative(unitId, figId, ax, ay, dx, dy, this.fxTmp);
    this.figureFx.startCastTrail(nowSec, unitId, figId, kind, color, ax, ay, dx, dy, { x: this.fxTmp.x, h: this.fxTmp.y, y: this.fxTmp.z });
    if (!heroFxKitOf(figId)) this.vfx.figureCastBurst(figId, kind, this.fxTmp.x, this.fxTmp.y, this.fxTmp.z, color);
  }

  /** Named passive & gesture staging hook used by headless attack verification recordings. */
  debugAttackShowcase(action: "ranged" | "melee" | CastKind | "splitVolley" | "charge" | "chainArc", targetIds: number[] = []): boolean {
    const v = this.latest;
    if (!v) return false;
    const selfId = v.self.id;
    const figId = this.figureIdOfEntity(selfId);
    const color = TEAM_COLOR[v.team];
    const nowSec = performance.now() / 1000;
    const sx = this.predictor.visualX;
    const sy = this.predictor.visualY;
    const first = targetIds.length > 0 ? this.lastPos.get(targetIds[0]) : undefined;
    const dx = first ? first.x - sx : this.predictor.facingX || 1;
    const dy = first ? first.y - sy : this.predictor.facingY || 0;
    const secPos = this.muzzleOfOperative(selfId, figId, sx, sy, dx, dy, this.fxTmp);
    if (action === "charge") {
      this.figureFx.setWeaponCharge(nowSec, selfId, figId, color, 1);
      return true;
    }
    if (action === "splitVolley") {
      const targets = targetIds
        .map((id) => ({ id, p: this.lastPos.get(id) }))
        .filter((x): x is { id: number; p: CombatBody } => Boolean(x.p))
        .map(({ id, p }) => ({ id, x: p.x, h: p.radius > 1 ? 2.2 : this.isOperative(id) ? 1.15 : 0.6, y: p.y }));
      if (targets.length === 0) return false;
      this.figureFx.triggerSplitVolley(nowSec, selfId, figId, color, { x: this.fxTmp.x, h: this.fxTmp.y, y: this.fxTmp.z }, targets);
      return true;
    }
    if (action === "chainArc") {
      const hops = [{ x: this.fxTmp.x, h: this.fxTmp.y, y: this.fxTmp.z }];
      for (const id of targetIds) {
        const p = this.lastPos.get(id);
        if (p) hops.push({ x: p.x, h: p.radius > 1 ? 2.2 : this.isOperative(id) ? 1.15 : 0.6, y: p.y });
      }
      if (hops.length < 2) return false;
      this.figureFx.triggerChainArc(nowSec, figId, color, hops);
      this.figureFx.setWeaponCharge(nowSec, selfId, figId, color, 0);
      return true;
    }
    if (action === "ranged" || action === "melee") {
      const f = this.units.figureOf(selfId);
      f?.director.attack(nowSec, action === "melee" ? "attack_melee" : "attack_ranged", true);
      if (action === "melee") this.figureFx.startAttackTrail(nowSec, selfId, figId, action, color, sx, sy, dx, dy, { x: this.fxTmp.x, h: this.fxTmp.y, y: this.fxTmp.z }, f?.director.lastAttackVariant ?? 0);
      this.vfx.figureMuzzle(figId, this.fxTmp.x, this.fxTmp.y, this.fxTmp.z, dx, dy, color, secPos);
      this.matchAudio?.onOwnAttack(sx, sy, v.self.attackRange, targetIds[0] ?? null, action === "melee");
      return true;
    }
    const clip = castClipFor(action, action === "target" ? "enemy" : "point");
    this.units.castStart(selfId, clip, 0.14, true);
    this.triggerFigureCastFx(selfId, action, sx, sy, dx, dy, color, nowSec);
    return true;
  }

  /** The damage look of a Program for its sounds. */
  private lookOf(casterId: number | null, program: string | null): string {
    return this.infoOf(this.seatOf(casterId), program)?.look ?? "tech";
  }

  /** For the smoke run: the Program side of the client (read-only, plus the shop's own buttons' actions). */
  programDebug(): {
    slots: (string | null)[];
    programs: { id: string; charges: number; maxCharges: number }[];
    aiming: number;
    lastAim: { reason: string | null; shapes: string[]; cmd: unknown } | null;
    shop: { open: boolean; draft: unknown; stats: Shop["stats"] };
    attack: AttackPredictor["stats"];
    cast: CastPredictor["stats"];
    queued: string | null;
    stages: Record<string, { stage: number; of: number; left: number }>;
    holograms: number;
    fogSources: number;
    recap: DeathRecap["last"];
    buildPrice: number;
    credits: number;
    canShop: boolean;
    selfEffects: string[];
    programHits: { program: string; amount: number; tick: number }[];
    build: string[];
    /** The innate Uplink (null where the switch is off): its id, its own slot as drawn, the server's state. */
    uplink: { id: string; bar: ReturnType<ActionBar["uplinkReport"]>; charges: number; maxCharges: number; fill: number } | null;
    /** The own channel as the figure shows it (the prediction's, in the present), and the server's cast state. */
    ownChannel: FigureState["channel"];
    casting: { kind: string; program: string } | null;
    inBase: boolean;
  } {
    const v = this.latest;
    const up = this.book.uplink;
    const upState = up ? v?.self.programs.find((p) => p.id === up.id) : undefined;
    return {
      uplink: up ? { id: up.id, bar: this.bar.uplinkReport(), charges: upState?.charges ?? 0, maxCharges: upState?.maxCharges ?? 0, fill: upState?.fill ?? 0 } : null,
      ownChannel: this.ownChannel(),
      casting: v?.self.casting ? { kind: v.self.casting.kind, program: v.self.casting.program } : null,
      inBase: v?.self.inBase ?? false,
      slots: this.bar.slots.slice(),
      programs: (v?.self.programs ?? []).map((p) => ({ id: p.id, charges: p.charges, maxCharges: p.maxCharges })),
      aiming: this.aiming?.slot ?? -1,
      lastAim: this.lastAim ? { reason: this.lastAim.reason, shapes: this.lastAim.shapes.map((s) => s.shape.kind), cmd: this.lastAim.cmd } : null,
      shop: { open: this.shop.open, draft: this.shop.draftBuild, stats: this.shop.stats },
      attack: this.attackPred.stats,
      cast: this.castPred.stats,
      queued: this.castQueue.current ? this.castQueue.current.info.id : null,
      stages: Object.fromEntries(
        (v?.self.build.programs ?? []).map((d) => {
          const s = this.stageNow(d.id, this.book.info(d));
          return [d.id, { stage: s.stage, of: s.of, left: s.left }];
        }),
      ),
      holograms: this.holo.size,
      fogSources: this.fog.sources,
      recap: this.recap.last,
      buildPrice: v?.self.buildPrice ?? 0,
      credits: v?.self.credits ?? 0,
      canShop: v?.self.canShop ?? false,
      selfEffects: (v?.self.effects ?? []).map((e) => e.kind),
      programHits: this.programHits.slice(),
      build: (v?.self.build.programs ?? []).map((p) => p.id),
    };
  }

  /** For the smoke run: shop actions that a player performs with clicks (the run also clicks the real buttons). */
  shopApi(): Shop {
    return this.shop;
  }

  dispose(): void {
    this.disposed = true;
    rememberFrameFigure(this.frameMeter.figure());
    cancelAnimationFrame(this.raf);
    this.stand?.dispose();
    this.raf = 0;
    document.removeEventListener("visibilitychange", this.onVisibility);
    this.matchAudio?.dispose();
    this.stopWatchingViewport();
    window.removeEventListener("keydown", this.onShift);
    window.removeEventListener("keyup", this.onShift);
    this.scripts?.dispose();
    this.shop.dispose();
    this.bar.dispose();
    this.recap.dispose();
    this.attackPred.dispose();
    this.holo.dispose();
    this.marks.dispose();
    this.scriptOverlay.dispose();
    this.input.dispose();
    this.hud.dispose();
    this.minimap.dispose();
    this.combat.numbers.clear();
    this.effects.dispose();
    this.figureFxRenderer.dispose();
    this.uplinkFxRenderer.dispose();
    this.sudoFx.dispose();
    this.sudoCutIn.dispose();
    this.vfx.dispose();
    this.units.dispose();
    this.unitModels.dispose();
    this.objectiveLayer.dispose();
    this.structures.dispose();
    this.kitView?.dispose();
    this.mapView.dispose();
    if (this.world) this.world.onReady = null;
    this.menu?.remove();
    this.bloom?.dispose();
    this.heroDepth?.dispose();
    this.coreOcclusion.dispose();
    this.streetOptics?.dispose();
    this.actorRim?.dispose();
    this.renderer.dispose();
    this.root.replaceChildren();
  }
}

