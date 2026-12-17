/**
 * HUSH ground layout and strike weights. Design: docs/unreal/modules/fx/hush.md,
 * section HushLayout.cpp. Browser reference: packages/client/src/game/hushFx/layout.ts:5-115.
 */
#pragma once

#include "CoreMinimal.h"
#include "Containers/Array.h"
#include "Containers/StaticArray.h"
#include "Math/Vector2D.h"

/** HUSH ground layout in map metres, with mesh yaws in radians. */
namespace CyberlaneHushLayout {
/** Ground directions and mesh yaw for an aim. */
struct FCyberlaneHushAim {
  /** Unit vector along the aim. */
  FVector2D U;
  /** Unit vector to the caster's right, (U.Y, -U.X). */
  FVector2D N;
  /** Yaw in radians that turns local +Z onto U. */
  double Yaw;
};

/** Order in which the five candle flames act. */
enum class ECyberlaneHushFlameOrder : uint8 {
  /** All five flames act at once. */
  Together,
  /** Flames act in sequence starting at the first. */
  InOrder,
  /** Flames act from both ends toward the middle. */
  OutsideIn
};

/** Weight of a ranged or melee combo step. */
struct FCyberlaneHushStrikeWeight {
  /** True on the third ranged or second melee step. */
  bool bHeavy;
  /** Size of the strike's shapes relative to the first step. */
  float Scale;
  /** Number of steps in the slab ribbon behind the forearm. */
  int32 Steps;
  /** Distance the body slides against the shot, in metres. */
  float Recoil;
  /** Hit-stop on the struck unit, in seconds. */
  float HitStop;
};

/** Yaws of a bronze door leaf hinged at the caster. */
struct FCyberlaneHushLeafSwing {
  /** Starting yaw in radians, crossed a little past the aim. */
  double From;
  /** Open yaw in radians, at the edge of the cone. */
  double To;
};

/** Aim from a map displacement in metres, using (1, 0) for a length below 1e-6. */
FCyberlaneHushAim AimOf(double Dx, double Dy);

/** Yaw in radians of an upright quad whose local +X points along the ground direction. */
double YawAlong(double DirX, double DirY);

/** Five points spaced by Spacing metres along the normalised axis, with point 2 at Centre. */
TStaticArray<FVector2D, 5> FlameRow(FVector2D Centre, FVector2D Axis, double Spacing);

/** Fraction of the sequence (0 to 1) at which flame I (0 to 4) acts in the given order. */
float FlameTurn(int32 I, ECyberlaneHushFlameOrder Order);

/** Number of flames lit at Progress (0 to 1), starting at one and adding one per fifth up to five. */
int32 LitCount(float Progress);

/** Strike weight for Combo in the three-step ranged or two-step melee sequence. */
FCyberlaneHushStrikeWeight StrikeWeight(int32 Combo, bool bMelee);

/** Slab distances along a cast of Length metres, starting 1.1 metres ahead and spaced by Pitch metres. */
TArray<double> Procession(double Length, double Pitch = 0.95);

/** Height in metres of wake slab I, repeating 2.1, 1.8, 1.5, 1.2 and 0.9. */
double WakeSlabHeight(int32 I);

/** Crossed and open leaf yaws for aim yaw and cone half-angle in radians, Side +1 right or -1 left. */
FCyberlaneHushLeafSwing LeafSwing(double AimYaw, double Half, int32 Side);

/** Count evenly spaced map points on a circle of radius R metres about Centre, starting toward map -Y. */
TArray<FVector2D> RimPoints(FVector2D Centre, double R, int32 Count);
}  // namespace CyberlaneHushLayout
