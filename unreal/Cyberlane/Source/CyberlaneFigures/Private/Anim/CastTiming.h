/**
 * Lines a cast's clip up with its release and times the dash coil.
 * docs/unreal/modules/Figures.md §4.4, casts and dashes.
 * Browser references: packages/client/src/game/figureAnim.ts
 * and packages/client/src/game/omaTimingSync.ts.
 */
#pragma once

#include "CoreMinimal.h"
#include "UObject/NameTypes.h"

/** Model clips and their markers. */
struct FCyberlaneModelInfo;

namespace cl::view {
/** The cast or dash with its start and release times. */
struct Action;
}  // namespace cl::view

/** Playback of a cast or dash at the current instant. */
struct FCyberlaneCastPlay {
  /** Clip selected for the cast shape or dash. */
  FName Clip;

  /** Playback position in seconds from the start of the clip. */
  float Time;

  /** Playback rate in clip seconds per second. */
  float Rate;

  /** Whether the cast or dash one-shot has ended. */
  bool bEnded;
};

/**
 * Aligns the cast marker with the action's release or times the figure's dash coil and leap.
 * Speed is the figure's movement speed in metres per second. Now is in seconds on the action clock.
 */
FCyberlaneCastPlay CyberlanePlanCast(const FCyberlaneModelInfo& Model, FName Figure, const cl::view::Action& Action, float Speed, double Now);
