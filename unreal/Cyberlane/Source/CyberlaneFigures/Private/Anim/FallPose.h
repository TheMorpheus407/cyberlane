#pragma once
#include "CoreMinimal.h"
#include "JointTurn.h"

/**
 * The death of an Operative on the screen (Figures.md 4.7; vfxElimination.ts fallFrame, figureAnim.ts): the delivered
 * `death` clip lasts 2.2 s and stands for a second before it drops; the designed fall scrubs it by a curve, so that
 * the body is hit, swings and lies within 0.46 s and then holds.
 */

/**
 * Where the death clip stands this long after the death: `down` x fall + (length - `down`) x settle. A clip without
 * a `down` marker (0 or less, or beyond the clip) takes the delivered share, 1.2 of 2.2 s.
 */
float CyberlaneFallClipTime(float SecondsSinceDeath, float DownMarker, float ClipLength);

/** LED power of a dead body: 1 to 0.38 across 0.045-0.125 s, then to 0 across 0.19-0.32 s. */
float CyberlaneFallLedPower(float SecondsSinceDeath);

/**
 * The drawn fall on top of the clip (vfxFallPose.ts 6-14, vfxElimination.ts fallFrame): seven joints, each turned in
 * its own space first by its recoil x contact, then by its swing x sweep, with contact = 1 - progress(0.070, 0.15)
 * and sweep = progress(0.070, 0.165) x (1 - progress(0.22, 0.36)) of the seconds since the death. Empty after
 * 0.36 s: the clip alone lies. For FCyberlaneBody::Turns.
 */
void CyberlaneFallTurns(float SecondsSinceDeath, TArray<FCyberlaneJointTurn>& Out);
