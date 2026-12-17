#pragma once
#include "CoreMinimal.h"
#include "CyberlaneFigureTable.h"
#include "client/view/entities.h"

/** One stretch of a walk clip in which a foot stands: when, and where the foot joint is as it comes down and lifts. */
struct FCyberlaneStance {
  /** Seconds into the clip; `To` may lie beyond the clip's length (the stance runs over the loop's seam). */
  float From = 0.f, To = 0.f;
  /** The foot joint in the model's space, metres: x to the model's side, y to its front. */
  FVector2D Down = FVector2D::ZeroVector, Up = FVector2D::ZeroVector;
};

/** One leg of a delivered model: the chain an IK solve bends, and its stances in the walk clip. */
struct FCyberlaneLeg {
  FName Upper, Lower, Foot;
  /** The joint the legs hang on (hips, pelvis, body); it is let down when a stride is longer than the leg. */
  FName Carrier;
  /** Upper and lower bone together, metres. */
  float Length = 0.5f;
  /** The foot joint at rest, model space, metres (x side, y front, z up): tells a mirrored import apart. */
  FVector Rest = FVector::ZeroVector;
  TArray<FCyberlaneStance> Stances;
};

/**
 * How a delivered model walks, measured from its file by Build/measure_stride.py (Content/Data/figures.json,
 * "gait"): the clip, the ground speed that holds its standing feet still at rate 1, and how far the stride can
 * be scaled before a leg is straight.
 */
struct FCyberlaneGait {
  FName Clip;
  float Length = 0.f;
  float Planted = 0.f;
  float Reach = 1.f;
  TArray<FCyberlaneLeg> Legs;
};

/** The walk of this frame: how fast the clip runs and how much longer or shorter than delivered its strides are. */
struct FCyberlanePace {
  float Rate = 1.f;
  float Stride = 1.f;
  /** The share of a clip's stance in which the foot stands. Below 1 the body is faster than its longest stride at
      its quickest pace carries it: it runs with flight, the feet off the ground for the rest. */
  float Plant = 1.f;
};

/** The gait of a model by its id ("oma", "drone_melee"), nullptr for a model without legs that stand (a hovering disc). */
const FCyberlaneGait* CyberlaneGaitOf(FName Model);

/**
 * Rate and stride for a body of `Scale` moving at `Speed` (m/s), such that rate x stride x planted speed x scale
 * is the body's speed: the standing foot travels back under the body exactly as fast as the body moves on.
 * A faster body takes longer steps first (up to the gait's reach) and quicker ones for the rest; a slower one
 * shorter and slower steps. Without a gait the clip runs at speed / `TableSpeed` as the browser client had it.
 */
FCyberlanePace CyberlanePace(const FCyberlaneGait* Gait, float TableSpeed, float Speed, float Scale, bool bOperative);

/**
 * 1, or -1 when the imported skeleton has the model's side axis mirrored against the delivered file (told by the
 * foot joints at rest). Logs once per model how far the imported rest pose is from the file's.
 */
float CyberlaneGaitMirror(const FCyberlaneGait& Gait, const struct FReferenceSkeleton& Skeleton, FName Model);

/** -CyberlaneGaitOff: walk as before this file (the table's speed, no planted feet), for a picture of the difference. */
bool CyberlaneGaitOff();
/** -CyberlaneGaitProbe: log every walking body's feet (CyberlaneFootProbe). */
bool CyberlaneGaitProbe();

/** The scale a body of the frame is drawn with (an Operative's Chassis Augment, a unit's model scale). */
float CyberlaneBodyScale(const cl::view::Entity& Body);

/** The pace of a body of the frame: what CyberlaneOperativeClip and CyberlaneUnitClip run the walk clip at. */
FCyberlanePace CyberlaneWalkPace(const FCyberlaneModelInfo& Model, const cl::view::Entity& Body);
