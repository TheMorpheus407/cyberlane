// Per-figure configuration for hit-tick-synchronized basic attacks (render-clock release,
// wind-up lead, projectile arrival alignment, and melee bolt suppression; zero three.js, zero DOM).
import type { AttackClip } from "./figureAnim.ts";
import { AFK_MELEE_HIT_MARKER, AFK_RANGED_FIRE_MARKER, AFK_WINDUP_LEAD_MELEE, AFK_WINDUP_LEAD_RANGED } from "./afkFx/attackSync.ts";
import {
  MAGPIE_MELEE_HIT_MARKER,
  MAGPIE_RANGED_FIRE_MARKER,
  MAGPIE_RELEASE_EPS,
  MAGPIE_TRAIL_LEAD,
  MAGPIE_WINDUP_LEAD_MELEE,
  MAGPIE_WINDUP_LEAD_RANGED,
} from "./magpieFx/attackSync.ts";
import {
  MVP_MELEE_HIT_MARKER,
  MVP_RANGED_FIRE_MARKER,
  MVP_RELEASE_EPS,
  MVP_WINDUP_LEAD_MELEE,
  MVP_WINDUP_LEAD_RANGED,
} from "./mvpFx/attackSync.ts";
import {
  HUSH_MELEE_HIT_MARKER,
  HUSH_MELEE_TRAIL_LEAD,
  HUSH_RANGED_FIRE_MARKER,
  HUSH_RELEASE_EPS,
  HUSH_WINDUP_LEAD_MELEE,
  HUSH_WINDUP_LEAD_RANGED,
} from "./hushFx/attackSync.ts";
import {
  OMA_MELEE_HIT_MARKER,
  OMA_RANGED_FIRE_MARKER,
  OMA_RELEASE_EPS,
  OMA_WINDUP_LEAD_MELEE,
  OMA_WINDUP_LEAD_RANGED,
} from "./omaTimingSync.ts";
import { OPAL_WINDUP_LEAD_MELEE, OPAL_WINDUP_LEAD_RANGED } from "./opalFx/attackSync.ts";
import {
  LUX_MELEE_HIT_MARKER,
  LUX_MELEE_TRAIL_LEAD,
  LUX_MELEE_WINDUP_LEAD,
  LUX_RANGED_WINDUP_LEAD,
  SUDO_MELEE_SNAP_MARKER,
  SUDO_RELEASE_EPS,
  SUDO_TRAIL_LEAD,
  SUDO_WINDUP_LEAD_MELEE,
  SUDO_WINDUP_LEAD_RANGED,
} from "./sudoAttackSync.ts";
import {
  VOLTY_MELEE_HIT_MARKER,
  VOLTY_RANGED_FIRE_MARKER,
  VOLTY_RELEASE_EPS,
  VOLTY_WINDUP_LEAD_MELEE,
  VOLTY_WINDUP_LEAD_RANGED,
} from "./voltyFx/attackSync.ts";

/** Clip time (seconds) at which HALO's mic is at full extension in `attack_ranged*` (the clips are authored to it). */
const HALO_RANGED_FIRE_MARKER = 0.2;
/** Clip time (seconds) at which HALO's whip crosses the target in `attack_melee*`. */
const HALO_MELEE_HIT_MARKER = 0.25;

export interface BasicAttackPrepTrail {
  /** Lead (seconds) before release/impact to start the live attack trail during wind-up. */
  lead: number;
  /** When true, pre-coil and release trail handling apply only to close-range melee (`false` = ranged and melee). */
  meleeOnly: boolean;
  /** Optional bone sampled as the trail's initial point on wind-up start (`null` = wait for renderer samples). */
  seedBone: string | null;
  /** Optional height clamp (meters) applied to seed, release, and fallback samples (`null` = unclamped). */
  maxSampleHeight: number | null;
  /** Minimum horizontal radius from trail origin required to append the release muzzle sample (`0` = always append). */
  minReleaseRadius: number;
  /** Optional trail-age fraction (0..1) to clamp `born` forward to on release so live sampling freezes (`null` = keep sampling). */
  freezeAgeFraction: number | null;
}

export interface BasicAttackSyncProfile {
  /** Sync ranged basic-attack release to the server launch tick in render-clock time. */
  syncRanged: boolean;
  /** Sync close-range melee strike peak to the server hit tick in render-clock time. */
  syncMelee: boolean;
  /** Fit predicted basic-projectile motion linearly onto `hitTick` with a short tip lead. */
  syncedArrival: boolean;
  /** Wind-up coil lead (seconds) before release for synced ranged basic attacks. */
  windupLeadRanged: number;
  /** Wind-up coil lead (seconds) before impact for synced melee basic attacks. */
  windupLeadMelee: number;
  /** Frame-quantization release tolerance (seconds). */
  releaseEps: number;
  /** Optional pre-coil attack-trail configuration started during wind-up (`null` = start trail on release only). */
  prepTrail: BasicAttackPrepTrail | null;
  /** When true, idle pre-coil falls back to `view.self.targetId` when `predictor.target` is null. */
  fallbackViewTarget: boolean;
  /** Optional per-clip attack strike/release marker overrides (seconds) passed to `ClipDirector`. */
  attackMarkers?: Partial<Record<AttackClip, number>>;
  /** When true, `ClipDirector` uses the figure's GLB `attack_*` durations instead of the shared table. */
  useGlbAttackDurations?: boolean;
}

/** Per-figure basic-attack sync entries; figures omitted here keep the default prediction path unchanged. */
export const BASIC_ATTACK_SYNC: Readonly<Record<string, BasicAttackSyncProfile>> = {
  afk: {
    syncRanged: true,
    syncMelee: true,
    syncedArrival: true,
    windupLeadRanged: AFK_WINDUP_LEAD_RANGED,
    windupLeadMelee: AFK_WINDUP_LEAD_MELEE,
    releaseEps: SUDO_RELEASE_EPS,
    prepTrail: null,
    fallbackViewTarget: false,
    attackMarkers: { attack_melee: AFK_MELEE_HIT_MARKER, attack_ranged: AFK_RANGED_FIRE_MARKER },
    useGlbAttackDurations: true,
  },
  sudo: {
    syncRanged: true,
    syncMelee: true,
    syncedArrival: true,
    windupLeadRanged: SUDO_WINDUP_LEAD_RANGED,
    windupLeadMelee: SUDO_WINDUP_LEAD_MELEE,
    releaseEps: SUDO_RELEASE_EPS,
    prepTrail: {
      lead: SUDO_TRAIL_LEAD,
      meleeOnly: false,
      seedBone: null,
      maxSampleHeight: 1.46,
      minReleaseRadius: 0.46,
      freezeAgeFraction: 0.28,
    },
    fallbackViewTarget: false,
    attackMarkers: { attack_melee: SUDO_MELEE_SNAP_MARKER },
    useGlbAttackDurations: true,
  },
  halo: {
    syncRanged: true,
    syncMelee: true,
    syncedArrival: true,
    // Each wind-up starts his clip at its first frame: the collar draw and the whip's coil are the attack's read.
    windupLeadRanged: HALO_RANGED_FIRE_MARKER,
    windupLeadMelee: HALO_MELEE_HIT_MARKER,
    releaseEps: SUDO_RELEASE_EPS,
    // The charge at the mic's head while he draws; sampled on the mic itself.
    prepTrail: {
      lead: SUDO_TRAIL_LEAD,
      meleeOnly: false,
      seedBone: "socket_hand_r",
      maxSampleHeight: null,
      minReleaseRadius: 0,
      freezeAgeFraction: null,
    },
    fallbackViewTarget: true,
    attackMarkers: { attack_melee: HALO_MELEE_HIT_MARKER, attack_ranged: HALO_RANGED_FIRE_MARKER },
    useGlbAttackDurations: true,
  },
  oma: {
    syncRanged: true,
    syncMelee: true,
    syncedArrival: true,
    windupLeadRanged: OMA_WINDUP_LEAD_RANGED,
    windupLeadMelee: OMA_WINDUP_LEAD_MELEE,
    releaseEps: OMA_RELEASE_EPS,
    prepTrail: null,
    fallbackViewTarget: false,
    attackMarkers: { attack_melee: OMA_MELEE_HIT_MARKER, attack_ranged: OMA_RANGED_FIRE_MARKER },
    useGlbAttackDurations: true,
  },
  mvp: {
    syncRanged: true,
    syncMelee: true,
    syncedArrival: true,
    windupLeadRanged: MVP_WINDUP_LEAD_RANGED,
    windupLeadMelee: MVP_WINDUP_LEAD_MELEE,
    releaseEps: MVP_RELEASE_EPS,
    prepTrail: null,
    fallbackViewTarget: false,
    attackMarkers: { attack_melee: MVP_MELEE_HIT_MARKER, attack_ranged: MVP_RANGED_FIRE_MARKER },
    useGlbAttackDurations: true,
  },
  hush: {
    syncRanged: true,
    syncMelee: true,
    syncedArrival: true,
    windupLeadRanged: HUSH_WINDUP_LEAD_RANGED,
    windupLeadMelee: HUSH_WINDUP_LEAD_MELEE,
    releaseEps: HUSH_RELEASE_EPS,
    prepTrail: {
      lead: HUSH_MELEE_TRAIL_LEAD,
      meleeOnly: false,
      seedBone: "socket_hand_r",
      maxSampleHeight: null,
      minReleaseRadius: 0,
      freezeAgeFraction: null,
    },
    fallbackViewTarget: false,
    attackMarkers: { attack_melee: HUSH_MELEE_HIT_MARKER, attack_ranged: HUSH_RANGED_FIRE_MARKER },
    useGlbAttackDurations: true,
  },
  opal: {
    syncRanged: true,
    syncMelee: true,
    syncedArrival: true,
    windupLeadRanged: OPAL_WINDUP_LEAD_RANGED,
    windupLeadMelee: OPAL_WINDUP_LEAD_MELEE,
    releaseEps: SUDO_RELEASE_EPS,
    prepTrail: null,
    fallbackViewTarget: false,
    useGlbAttackDurations: true,
  },
  lux: {
    syncRanged: true,
    syncMelee: true,
    syncedArrival: true,
    windupLeadRanged: LUX_RANGED_WINDUP_LEAD,
    windupLeadMelee: LUX_MELEE_WINDUP_LEAD,
    releaseEps: SUDO_RELEASE_EPS,
    prepTrail: {
      lead: LUX_MELEE_TRAIL_LEAD,
      meleeOnly: true,
      seedBone: "socket_hand_r",
      maxSampleHeight: 1.85,
      minReleaseRadius: 0,
      freezeAgeFraction: null,
    },
    fallbackViewTarget: true,
    attackMarkers: { attack_melee: LUX_MELEE_HIT_MARKER },
    useGlbAttackDurations: true,
  },
  magpie: {
    syncRanged: true,
    syncMelee: true,
    syncedArrival: true,
    windupLeadRanged: MAGPIE_WINDUP_LEAD_RANGED,
    windupLeadMelee: MAGPIE_WINDUP_LEAD_MELEE,
    releaseEps: MAGPIE_RELEASE_EPS,
    prepTrail: {
      lead: MAGPIE_TRAIL_LEAD,
      meleeOnly: false,
      seedBone: "socket_hand_r",
      maxSampleHeight: null,
      minReleaseRadius: 0,
      freezeAgeFraction: null,
    },
    fallbackViewTarget: false,
    attackMarkers: { attack_melee: MAGPIE_MELEE_HIT_MARKER, attack_ranged: MAGPIE_RANGED_FIRE_MARKER },
    useGlbAttackDurations: true,
  },
  volty: {
    syncRanged: true,
    syncMelee: true,
    syncedArrival: true,
    windupLeadRanged: VOLTY_WINDUP_LEAD_RANGED,
    windupLeadMelee: VOLTY_WINDUP_LEAD_MELEE,
    releaseEps: VOLTY_RELEASE_EPS,
    prepTrail: null,
    fallbackViewTarget: false,
    attackMarkers: { attack_melee: VOLTY_MELEE_HIT_MARKER, attack_ranged: VOLTY_RANGED_FIRE_MARKER },
    useGlbAttackDurations: true,
  },
};

/** Figures that suppress the predicted ranged bolt mesh on close-range melee strikes. */
const HIDE_MELEE_BOLT: ReadonlySet<string> = new Set(["volty", "sudo", "halo", "oma", "hush", "lux", "magpie", "afk", "mvp", "opal"]);

export function basicAttackSyncFor(figureId: string | null | undefined): BasicAttackSyncProfile | null {
  if (!figureId) return null;
  return BASIC_ATTACK_SYNC[figureId] ?? null;
}

export function prepTrailFor(sync: BasicAttackSyncProfile | null | undefined, melee: boolean): BasicAttackPrepTrail | null {
  const cfg = sync?.prepTrail;
  if (!cfg) return null;
  if (cfg.meleeOnly && !melee) return null;
  return cfg;
}

export function hidesMeleeBolt(figureId: string | null | undefined): boolean {
  return Boolean(figureId && HIDE_MELEE_BOLT.has(figureId));
}
