// Pre-allocated fixed-size pool factories for FigureFxPlanner (pure, zero DOM/three.js).
import type { ActiveTrail, ChainArc, SplitBolt } from "./types.ts";

export const MAX_TRAILS = 32;
export const MAX_TRAIL_SAMPLES = 24;
export const MAX_SPLIT_BOLTS = 24;
export const MAX_CHAIN_ARCS = 20;
export const MAX_CHAIN_HOPS = 5;

export function createTrailPool(): ActiveTrail[] {
  const trails: ActiveTrail[] = [];
  for (let i = 0; i < MAX_TRAILS; i++) {
    trails.push({
      active: false,
      unitId: -1,
      figureId: "sudo",
      teamColor: 0xffffff,
      accentColor: 0xffffff,
      style: 0,
      sweepMode: "overhead",
      bone: "socket_hand_r",
      width: 0.2,
      arcRadius: 1.2,
      arcHeight: 1.2,
      arcSpanRad: Math.PI * 0.7,
      sideBias: 0,
      trackBone: false,
      trackMaxAge: 0.50,
      trackMaxHeight: Infinity,
      trackReversalMinStep: 0.04,
      originX: 0,
      originY: 0,
      dirX: 1,
      dirY: 0,
      born: 0,
      life: 0.25,
      sampleCount: 0,
      samplesX: new Float32Array(MAX_TRAIL_SAMPLES),
      samplesH: new Float32Array(MAX_TRAIL_SAMPLES),
      samplesY: new Float32Array(MAX_TRAIL_SAMPLES),
    });
  }
  return trails;
}

export function createSplitBoltPool(): SplitBolt[] {
  const bolts: SplitBolt[] = [];
  for (let i = 0; i < MAX_SPLIT_BOLTS; i++) {
    bolts.push({
      active: false,
      figureId: "sudo",
      teamColor: 0xffffff,
      sourceId: -1,
      targetId: -1,
      x: 0,
      h: 1.2,
      y: 0,
      dx: 1,
      dy: 0,
      targetX: 0,
      targetH: 0.8,
      targetY: 0,
      born: 0,
      duration: 0.25,
      travel: 0,
      length: 1.6,
      width: 0.36,
    });
  }
  return bolts;
}

export function createChainArcPool(): ChainArc[] {
  const arcs: ChainArc[] = [];
  for (let i = 0; i < MAX_CHAIN_ARCS; i++) {
    arcs.push({
      active: false,
      figureId: "sudo",
      teamColor: 0xffffff,
      accentColor: 0xffffff,
      style: 2,
      width: 0.16,
      jitter: 0.24,
      seed: 0,
      born: 0,
      life: 0.28,
      hopCount: 0,
      hopsX: new Float32Array(MAX_CHAIN_HOPS),
      hopsH: new Float32Array(MAX_CHAIN_HOPS),
      hopsY: new Float32Array(MAX_CHAIN_HOPS),
    });
  }
  return arcs;
}
