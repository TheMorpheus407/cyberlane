// The layered 3D ability effects of every figure that has a kit (`heroFx/registry.ts`); SUDO's was the first.
// The manager owns the substrate and the bookkeeping, a figure's kit decides what each beat looks like:
// Pooled 3D sculpted meshes (slashes, spiral ribbons, 8-segment spinner crowns/rings, energy domes,
// volumetric columns, rail-lances, refraction rings, key-paw circuit ground seals), real-mesh dash
// holographic afterimages, single-draw-call instanced sparks/shards/embers, dynamic wet-ground & figure
// point lights, visual hit-stop envelopes, and 10-figure density throttling. Zero runtime heap allocations.
// The pools live in one `FxMeshEngine`; a kit that keeps more per match (its own meshes on sockets, ribbons,
// memory per unit) brings a stage, which is built, stepped and disposed here.
import * as THREE from "three";
import { FxLightPool } from "../fxLights.ts";
import type { ActiveUplinkChannel, UplinkTransition } from "../uplinkState.ts";
import type { CastKind } from "../figureFx/types.ts";
import {
  makeCornerBracketsGeo,
  makeColumnGeo,
  makeDashRibbonGeo,
  makeDomeArcGeo,
  makeFanBladeGeo,
  makeDomeGeo,
  makeGroundSealGeo,
  makeHelixBeamGeo,
  makeLanceGeo,
  makeOverheadWhipGeo,
  makeSlashArcGeo,
  makeSpinnerRingGeo,
  makeSpiralRibbonGeo,
  makeStarburstSpikesGeo,
} from "./geometries.ts";
import { HologramGhostPool } from "./ghostSnapshot.ts";
import { FxMeshEngine } from "./meshEngine.ts";
import type { FxPoolSpec } from "./meshEngine.ts";
import { BEAM_FRAG, GROUND_SEAL_FRAG, SPINNER_FRAG, STARBURST_FRAG, VOLUME_FRAG } from "./shaders.ts";
import { ShaderWarmup } from "./shaderWarmup.ts";
import { SparkKind, SudoSparkPool } from "./sparks.ts";
import { STROKE_FRAG } from "./strokeShader.ts";
import { updateFigureWindows } from "./figureWindow.ts";
import type { FigureSpot } from "./figureWindow.ts";
import { sudoFlowNoiseTexture } from "./textures.ts";

import type { BoneWorld, HeroCast, HeroFxKit, HeroKitStage, KitStageHost } from "../heroFx/heroKit.ts";
import { heroFxKitOf } from "../heroFx/registry.ts";
import { BodyMotion } from "./bodyMotion.ts";
import type { CastShape } from "./castShape.ts";
import type { FxMeshConfig, FxPool } from "./fxKit.ts";
import { WISP_HALF_SPAN } from "./qLanceFx.ts";
import { SUDO_APRICOT } from "./fxKit.ts";

/** A wind-up step older than this belongs to an attack that was cancelled, not to the release at hand. */
const MELEE_STEP_WINDOW = 0.3;

export { SUDO_APRICOT };

interface PendingBurst {
  dueAt: number;
  fn: (now: number) => void;
}

export class SudoFxManager implements KitStageHost {
  readonly lights = new FxLightPool();
  readonly sparks: SudoSparkPool;
  readonly ghosts: HologramGhostPool;
  readonly motion = new BodyMotion();
  /** Set by the game: turns a kick request into a camera kick for the viewer's own Operative. */
  onKick: ((unitId: number, dirX: number, dirZ: number, strengthPx: number, durationMs: number) => void) | null = null;

  /** The shared pools by their `FxPool` name, and the pools of the kits in this match by the names they declare. */
  private readonly meshes: FxMeshEngine<string>;
  private readonly warmup: ShaderWarmup;
  /** What the kits of this match keep beyond their pools (`HeroFxKit.stage`). */
  private readonly stages: HeroKitStage[] = [];

  private readonly uplinkMoteAt = new Map<number, number>();

  /** Scheduled windup->peak releases for Program casts (exact server wind-up timing!). */
  private readonly scheduled: PendingBurst[] = [];

  /** Per-unit visual hit-stop freeze timers (seconds remaining, visual-only — never touches sim or attack sync!). */
  private readonly hitStopUntil = new Map<number, number>();
  /** Unit -> time its melee step-in was begun in the wind-up, so the release does not step again. */
  private readonly meleeStepAt = new Map<number, number>();
  private readonly dashTrailEmitAt = new Map<number, number>();
  /** Q shots in flight: where each was first seen, when it was last seen and last shed a spark. */
  private readonly shots = new Map<number, { sx: number; sy: number; seen: number; shed: number }>();
  /** Unit -> its cast whose release waits for `releaseCast`. */
  private readonly heldCasts = new Map<number, { kit: HeroFxKit; cast: HeroCast }>();

  /** Density scaling factor in [0.42, 1.0] computed each frame so 10 figures casting stay crisp at 60 FPS. */
  budgetScale = 1.0;

  /**
   * `figureIds`: the figures of this match; the pools and stages of their kits are built (and their shaders warmed)
   * here. `boneWorld` is the stages' bone lookup: false for a bone the skeleton does not have.
   */
  constructor(scene: THREE.Scene, figureIds: Iterable<string> = [], boneWorld: BoneWorld = () => false) {
    this.sparks = new SudoSparkPool(scene);
    this.ghosts = new HologramGhostPool(scene);

    const gSlash = makeSlashArcGeo(Math.PI * 1.54, 0.22, 1.0, 56, 7);
    const gSpiral = makeSpiralRibbonGeo(1.05, 0.08, 0.95, 0.68, 1.14, 0.38, 60);
    const gSpinner = makeSpinnerRingGeo(0.56, 1.0, 0.085, 0.22);
    const gStarburst = makeStarburstSpikesGeo(18);
    const gDome = makeDomeGeo(40, 18);
    const gColumn = makeColumnGeo(0.86, 36, 8);
    const gHelix = makeHelixBeamGeo(2.6, 0.52, 0.16, 48);
    const gWhip = makeOverheadWhipGeo(44);
    const gSeal = makeGroundSealGeo();
    const gDashRibbon = makeDashRibbonGeo(38);
    const gLance = makeLanceGeo();
    const gDomeArc = makeDomeArcGeo();
    const gFanBlade = makeFanBladeGeo();
    const gWisp = makeSlashArcGeo(WISP_HALF_SPAN * 2, 0.86, 1.0, 32, 2);
    const gCornerBrackets = makeCornerBracketsGeo();
    const gArcLine = makeSlashArcGeo(Math.PI * 1.25, 0.94, 1.0, 48, 2);
    // Premultiplied Alpha (One, OneMinusSrcAlpha) on every 3D VFX pool preserves electric hot-magenta & fiery apricot
    // saturation, keeps outer plasma glow purely luminous over figures & health bars, and prevents white-out clipping!
    // Ground seals fade through `uParam.w`; every other pool passes its `p3` there.
    const pool = (geometry: THREE.BufferGeometry, fragmentShader: string, count: number, renderOrder: number, noise: boolean): FxPoolSpec => ({ geometry, fragmentShader, count, renderOrder, noise });
    const specs: Record<string, FxPoolSpec> = {
      seals: { ...pool(gSeal, GROUND_SEAL_FRAG, 16, 6.45, true), groundFade: true },
      slashes: pool(gSlash, STROKE_FRAG, 30, 8.7, true),
      spirals: pool(gSpiral, STROKE_FRAG, 22, 8.8, true),
      spinners: pool(gSpinner, SPINNER_FRAG, 30, 8.9, false),
      starbursts: pool(gStarburst, STARBURST_FRAG, 24, 9.05, false),
      domes: pool(gDome, VOLUME_FRAG, 10, 8.3, true),
      columns: pool(gColumn, VOLUME_FRAG, 12, 8.5, true),
      helices: pool(gHelix, STROKE_FRAG, 10, 8.98, true),
      whips: pool(gWhip, STROKE_FRAG, 6, 8.88, true),
      dashRibbons: pool(gDashRibbon, STROKE_FRAG, 8, 8.85, true),
      arcLines: pool(gArcLine, STROKE_FRAG, 24, 8.72, true),
      lances: pool(gLance, BEAM_FRAG, 12, 8.96, true),
      domeArcs: pool(gDomeArc, STROKE_FRAG, 14, 8.8, true),
      fanBlades: pool(gFanBlade, STROKE_FRAG, 10, 8.75, true),
      cornerBrackets: pool(gCornerBrackets, BEAM_FRAG, 6, 9.0, true),
      wisps: pool(gWisp, STROKE_FRAG, 16, 8.7, true),
    } satisfies Record<FxPool, FxPoolSpec>;
    // A kit's own shapes exist only in matches its figure plays in.
    const figures = [...new Set(figureIds)];
    const kitPools: string[] = [];
    for (const id of figures) {
      for (const [name, spec] of Object.entries(heroFxKitOf(id)?.pools ?? {})) {
        if (specs[name]) continue;
        specs[name] = { ...pool(spec.geometry(), spec.fragment, spec.count, spec.renderOrder, spec.noise), groundFade: spec.groundFade, vertexShader: spec.vertex };
        kitPools.push(name);
      }
    }
    this.meshes = new FxMeshEngine(scene, specs, sudoFlowNoiseTexture());
    const warm: THREE.Material[] = [
      ...(["slashes", "spinners", "starbursts", "domes", "lances", "seals"] as const).map((name) => this.meshes.material(name)),
      this.ghosts.material,
      ...kitPools.map((name) => this.meshes.material(name)),
    ];
    this.warmup = new ShaderWarmup(scene, warm);
    for (const id of figures) {
      const stage = heroFxKitOf(id)?.stage?.(scene, this, boneWorld);
      if (stage) this.stages.push(stage);
    }
  }

  kick(unitId: number, dirX: number, dirZ: number, strengthPx: number, durationMs: number): void {
    this.onKick?.(unitId, dirX, dirZ, strengthPx, durationMs);
  }

  emit(pool: FxPool | (string & {}), now: number, life: number, x: number, y: number, z: number, teamHex: number, accentHex: number, cfg: FxMeshConfig): void {
    // A pool of a kit whose figure is not in this match (an effect asked for by mistake) draws nothing.
    if (this.meshes.has(pool)) this.meshes.emit(pool, now, life, x, y, z, teamHex, accentHex, cfg);
  }

  /** Runs `fn` in the first frame at or after `dueAt`. */
  schedule(dueAt: number, fn: (now: number) => void): void {
    this.scheduled.push({ dueAt, fn });
  }

  /** Returns true while a struck target or attacker is in a 2-3 frame visual-only hit-stop accent. */
  inHitStop(unitId: number, now: number): boolean {
    const until = this.hitStopUntil.get(unitId);
    return until !== undefined && now < until;
  }

  /** Triggers a brief visual-only hit-stop pulse on a unit (35..55 ms) without altering server timing. */
  triggerHitStop(unitId: number, now: number, durationSec: number): void {
    const target = now + durationSec;
    const prev = this.hitStopUntil.get(unitId) ?? 0;
    if (target > prev) this.hitStopUntil.set(unitId, target);
  }

  scaledCount(n: number): number {
    return Math.max(2, Math.round(n * this.budgetScale));
  }

  // -----------------------------------------------------------------------------------------------------------------
  // Beats of a figure's kit. Every call names the figure; a figure without a kit draws nothing here.
  // -----------------------------------------------------------------------------------------------------------------

  /** The kit's charge bone for the wind-up of a basic attack, if it draws one. */
  prepBoneOf(figureId: string | null): string | null {
    return heroFxKitOf(figureId)?.prepBone ?? null;
  }

  onBasicPrep(figureId: string | null, now: number, unitId: number, mx: number, mh: number, my: number, teamHex: number, progress: number): void {
    heroFxKitOf(figureId)?.basicPrep(this, now, unitId, mx, mh, my, teamHex, progress);
  }

  onBasicRangedRelease(figureId: string | null, now: number, unitId: number, ox: number, oy: number, mx: number, mh: number, my: number, dx: number, dy: number, teamHex: number, comboStep: number): void {
    heroFxKitOf(figureId)?.basicRangedRelease(this, now, unitId, ox, oy, mx, mh, my, dx, dy, teamHex, comboStep);
  }

  /** The own figure's melee wind-up, `releaseIn` seconds before the release the attack clip is timed to. */
  onBasicMeleeWindup(figureId: string | null, now: number, unitId: number, dx: number, dy: number, releaseIn: number): void {
    const kit = heroFxKitOf(figureId);
    if (!kit) return;
    this.meleeStepAt.set(unitId, now);
    kit.basicMeleeWindup(this, now, unitId, dx, dy, releaseIn);
  }

  onBasicMeleeRelease(figureId: string | null, now: number, unitId: number, ox: number, oy: number, dx: number, dy: number, teamHex: number, comboStep: number): void {
    const kit = heroFxKitOf(figureId);
    if (!kit) return;
    const stepped = now - (this.meleeStepAt.get(unitId) ?? -Infinity) < MELEE_STEP_WINDOW;
    this.meleeStepAt.delete(unitId);
    kit.basicMeleeRelease(this, now, unitId, ox, oy, dx, dy, teamHex, comboStep, stepped);
  }

  /** Called on the server's hit tick; the time of this call is the truth the effect hangs on. */
  onBasicHit(figureId: string | null, now: number, targetId: number, tx: number, th: number, ty: number, dx: number, dy: number, teamHex: number, comboStep: number, isMelee: boolean, sx?: number, sy?: number): void {
    heroFxKitOf(figureId)?.basicHit(this, now, targetId, tx, th, ty, dx, dy, teamHex, comboStep, isMelee, sx, sy);
  }

  /**
   * Called on cast initiation: the kit draws its anticipation at once, and its release is scheduled for the end of
   * the wind-up, which is when the server releases the cast.
   */
  onCastStart(
    figureId: string | null,
    now: number,
    opts: {
      unitId: number;
      castKind: CastKind;
      ox: number;
      oy: number;
      ax: number;
      ay: number;
      mx: number;
      mh: number;
      my: number;
      radius: number;
      angleDeg: number;
      length: number;
      width: number;
      windupSec: number;
      teamHex: number;
      programId: string;
      isUltimate: boolean;
      targetId: number | null;
      sourceRoot?: THREE.Object3D | null;
    },
    holdRelease = false,
  ): void {
    const kit = heroFxKitOf(figureId);
    if (!kit) return;
    const { unitId, castKind, ox, oy, ax, ay, mx, mh, my, radius, angleDeg, length, width, windupSec, teamHex, isUltimate, sourceRoot } = opts;
    const dx = ax - ox;
    const dy = ay - oy;
    const dist = Math.hypot(dx, dy);
    const ux = dist > 1e-4 ? dx / dist : 1;
    const uy = dist > 1e-4 ? dy / dist : 0;
    const yaw = Math.atan2(ux, uy);
    const delay = Math.max(0.02, Math.min(0.45, windupSec));

    const shape: CastShape = { unitId, ox, oy, ax, ay, ux, uy, yaw, mx, mh, my, radius, angleDeg, length, width, windup: delay, teamHex };
    const cast: HeroCast = { kind: castKind, shape, ultimate: isUltimate, dashLength: this.dashLength(length, dist), sourceRoot: sourceRoot ?? null };
    kit.castAnticipation(this, now, cast);
    if (holdRelease) this.heldCasts.set(unitId, { kit, cast });
    else this.schedule(now + delay, (at) => kit.castRelease(this, at, cast));
  }

  /**
   * Draws the release of a cast begun with `holdRelease`: for a figure whose casts the game times to the server's
   * tick itself, the release is drawn when the game says so and not after the wind-up's nominal length. A cast that
   * is cancelled is never released; the next cast of the unit replaces it.
   */
  releaseCast(unitId: number, now: number): void {
    const held = this.heldCasts.get(unitId);
    if (!held) return;
    this.heldCasts.delete(unitId);
    held.kit.castRelease(this, now, held.cast);
  }

  private dashLength(length: number, dist: number): number {
    return Math.max(2.8, Math.min(8, length > 0.2 ? length : Math.max(3.2, dist)));
  }

  /** Called every frame a Program shot of a figure with a kit is visible; the kit learns where the shot was first seen. */
  onProgramProjectileFrame(figureId: string | null, now: number, projId: number, x: number, h: number, y: number, dx: number, dy: number, teamHex: number): void {
    const kit = heroFxKitOf(figureId);
    if (!kit) return;
    const l = Math.hypot(dx, dy) || 1;
    let shot = this.shots.get(projId);
    if (!shot || now - shot.seen > 0.3) {
      shot = { sx: x, sy: y, seen: now, shed: 0 };
      this.shots.set(projId, shot);
    }
    shot.seen = now;
    const shed = now - shot.shed >= 0.03;
    if (shed) shot.shed = now;
    kit.projectileFrame(this, now, projId, shot.sx, shot.sy, x, h, y, dx / l, dy / l, teamHex, shed);
  }

  /** Called per frame while a figure with a kit moves at dash speed. */
  onDashFrame(figureId: string | null, now: number, unitId: number, x: number, y: number, dx: number, dy: number, teamHex: number): void {
    const kit = heroFxKitOf(figureId);
    if (!kit) return;
    const l = Math.hypot(dx, dy) || 1;
    const emit = now - (this.dashTrailEmitAt.get(unitId) ?? 0) >= 0.03;
    if (emit) this.dashTrailEmitAt.set(unitId, now);
    kit.dashFrame(this, now, unitId, x, y, dx / l, dy / l, teamHex, emit);
  }

  /** Per-target contact when a Program of a figure with a kit deals damage. */
  onProgramHit(figureId: string | null, now: number, targetId: number, tx: number, th: number, ty: number, dx: number, dy: number, teamHex: number, shapeKind: string | undefined, isUltimate: boolean): void {
    heroFxKitOf(figureId)?.programHit(this, now, targetId, tx, th, ty, dx, dy, teamHex, shapeKind, isUltimate);
  }

  /** Draws the running Uplink channels and this frame's transitions of every figure with a kit. */
  syncUplink(now: number, channels: readonly ActiveUplinkChannel[], transitions: readonly UplinkTransition[], boneWorld: BoneWorld): void {
    for (const ch of channels) {
      const kit = ch.active ? heroFxKitOf(ch.figureId) : null;
      if (!kit) continue;
      const mote = now - (this.uplinkMoteAt.get(ch.unitId) ?? 0) >= kit.uplinkMoteInterval(ch.progress, ch.anticipation);
      if (mote) this.uplinkMoteAt.set(ch.unitId, now);
      kit.uplinkChannel(this, now, ch, boneWorld, mote);
    }
    for (const tr of transitions) heroFxKitOf(tr.figureId)?.uplinkTransition(this, now, tr);
  }

  onTakeHit(figureId: string | null, now: number, unitId: number, sx: number, sh: number, sy: number, dx: number, dy: number, attackerHex: number, heavy: boolean): void {
    heroFxKitOf(figureId)?.takeHit(this, now, unitId, sx, sh, sy, dx, dy, attackerHex, heavy);
  }

  onKill(figureId: string | null, now: number, vx: number, vy: number, teamHex: number): void {
    heroFxKitOf(figureId)?.kill(this, now, vx, vy, teamHex);
  }

  onDeath(figureId: string | null, now: number, sx: number, sy: number, teamHex: number): void {
    heroFxKitOf(figureId)?.death(this, now, sx, sy, teamHex);
  }

  onRespawn(figureId: string | null, now: number, bx: number, by: number, teamHex: number): void {
    heroFxKitOf(figureId)?.respawn(this, now, bx, by, teamHex);
  }

  /** Every frame a basic shot of a figure with a kit is in flight (`dx`, `dy` need not be normalised). */
  onBasicShotFrame(figureId: string | null, now: number, shotId: number, x: number, h: number, y: number, dx: number, dy: number, teamHex: number, comboStep: number): void {
    const l = Math.hypot(dx, dy) || 1;
    heroFxKitOf(figureId)?.basicShotFrame?.(this, now, shotId, x, h, y, dx / l, dy / l, teamHex, comboStep);
  }

  /** Every frame of the own figure's basic-attack wind-up (`HeroFxKit.basicWindupFrame`). */
  onBasicWindupFrame(figureId: string | null, now: number, unitId: number, melee: boolean, releaseIn: number): void {
    heroFxKitOf(figureId)?.basicWindupFrame?.(this, now, unitId, melee, releaseIn);
  }

  /** Once as the own figure's basic-attack wind-up starts (`HeroFxKit.basicWindupStart`). */
  onBasicWindupStart(figureId: string | null, now: number, unitId: number, melee: boolean, ox: number, oy: number, dx: number, dy: number, teamHex: number, comboStep: number, releaseIn: number): void {
    heroFxKitOf(figureId)?.basicWindupStart?.(this, now, unitId, melee, ox, oy, dx, dy, teamHex, comboStep, releaseIn);
  }

  /** Every frame a figure with a kit is drawn. */
  onFigureFrame(figureId: string | null, now: number, unitId: number, x: number, y: number, teamHex: number, boneWorld: BoneWorld): void {
    heroFxKitOf(figureId)?.figureFrame?.(this, now, unitId, x, y, teamHex, boneWorld);
  }

  // -----------------------------------------------------------------------------------------------------------------
  // Frame Update
  // -----------------------------------------------------------------------------------------------------------------

  update(now: number, dt: number, camera: THREE.PerspectiveCamera, figures: Iterable<FigureSpot>): void {
    updateFigureWindows(camera, figures, camera.aspect);
    if (!this.warmup.done) {
      // The spark program is instanced and cannot share the warm-up triangle: one spark far below the road draws it.
      this.sparks.emit(now, SparkKind.Ember, 0, -80, 0, 0, 0, 0, 0xffffff, 0.01, 0.05, 0.1);
      this.warmup.step();
    }
    // 1. Fire any due windup->peak releases
    for (let i = this.scheduled.length - 1; i >= 0; i--) {
      if (now >= this.scheduled[i].dueAt) {
        const item = this.scheduled[i];
        this.scheduled.splice(i, 1);
        item.fn(now);
      }
    }

    // 2. Clean expired hit-stop timestamps
    for (const [uid, until] of this.hitStopUntil) {
      if (now >= until) this.hitStopUntil.delete(uid);
    }

    // 3. Step all 3D mesh pools and the kits' stages & count active meshes for automatic 10-figure density budgeting!
    let activeMeshes = this.meshes.step(now, this.budgetScale, camera, true);
    for (const stage of this.stages) activeMeshes += stage.update(now, camera);

    // 4. Adaptive 10-figure fight readability budget: when >18 3D FX meshes or >260 sparks are alive simultaneously,
    // smoothly scale secondary particle counts & brightness down to keep 60 FPS and crisp silhouettes!
    const load = Math.max(activeMeshes / 26, this.sparks.liveCount / 320);
    const targetBudget = load > 0.7 ? Math.max(0.45, 1.0 - (load - 0.7) * 0.65) : 1.0;
    this.budgetScale += (targetBudget - this.budgetScale) * Math.min(1, dt * 8);

    this.ghosts.update(now);
    this.sparks.update(now, dt, camera);
    this.lights.update(now, this.budgetScale);
  }

  dispose(): void {
    this.warmup.dispose();
    this.lights.clear();
    this.sparks.dispose();
    this.ghosts.dispose();
    this.meshes.dispose();
    for (const stage of this.stages) stage.dispose();
  }
}
