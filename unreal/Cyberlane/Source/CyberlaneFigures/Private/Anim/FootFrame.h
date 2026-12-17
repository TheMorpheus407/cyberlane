#pragma once
#include "CoreMinimal.h"

class UAnimSequence;

/** Where one foot belongs this frame, in the mesh component's space (centimetres, x side, y front). */
struct FCyberlaneFootTarget {
  FName Upper, Lower, Foot;
  /** True: the foot is at `Stance` (standing, or carried there in a run's flight, `Lift` above the clip's height).
      False: it swings as the clip swings it, the stride scaled about `Centre`. */
  bool bStance = false;
  /** True while it stands on its spot of the street; `World` is that spot (Unreal world, centimetres; for the probe). */
  bool bPinned = false;
  FVector2D World = FVector2D::ZeroVector;
  float Lift = 0.f;
  /** 1: the foot is held at `Stance` in full, whatever the walk clip's share of the blend (a start). */
  float Hold = 0.f;
  FVector2D Stance = FVector2D::ZeroVector;
  FVector2D Centre = FVector2D::ZeroVector;
  /** What is left of the place it lifted off from, fading while it swings. */
  FVector2D Offset = FVector2D::ZeroVector;
};

/** The feet of one body for one frame: made on the game thread (FCyberlaneFootPlant), applied where the pose is evaluated. */
struct FCyberlaneFootFrame {
  /** The walk clip the feet belong to; nullptr: nothing is planted. */
  const UAnimSequence* Walk = nullptr;
  FName Carrier;
  float Stride = 1.f;
  /** The way the body travels, in the component's space (unit vector; the model's front is +y). */
  FVector2D Axis = FVector2D(0.0, 1.0);
  TArray<FCyberlaneFootTarget, TInlineAllocator<6>> Feet;
};
