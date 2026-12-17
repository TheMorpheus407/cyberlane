// Where an Operative's attacks and casts leave: the one rule for the dispatch (the beats' `At`) and for the shared
// files that find it themselves in a per-frame pass. docs/unreal/modules/fx/shared.md, "BeatDispatch", "Muzzle `At`".
// Browser reference: game.ts:4278-4309 (muzzleOfOperative).
#pragma once

#include "CoreMinimal.h"
#include "CyberlaneFxRuntime.h"
#include "Runtime/FrameRead.h"

/**
 * An Operative's muzzle: its figure's muzzle socket with its offset (Figures); if that does not answer, 0.20 m
 * along the aim at 1.15 m above its feet. SUDO's tail may lie behind her or low: if it is less than 0.15 m ahead
 * of her along the aim or below 0.55 m, the point is 0.95 m along the aim at 1.28 m; and her point is always moved
 * a further 0.48 m along the aim. Feet in Unreal centimetres; Aim any vector along the aim on the ground.
 */
inline FVector CyberlaneFxOperativeMuzzle(const FCyberlaneFxRuntime& Fx, cl::view::EntityId Unit, FName Figure, const FVector& Feet, const FVector& Aim) {
  using CyberlaneFxRead::Metres;
  static const FName Sudo(TEXT("sudo"));
  const FVector Along = Aim.GetSafeNormal2D();
  FVector At;
  if (!Fx.Muzzle(Unit, At)) At = Feet + Along * Metres(0.20) + FVector(0.0, 0.0, Metres(1.15));
  if (Figure == Sudo) {
    if (FVector::DotProduct(At - Feet, Along) < Metres(0.15) || At.Z < Metres(0.55)) At = Feet + Along * Metres(0.95) + FVector(0.0, 0.0, Metres(1.28));
    At += Along * Metres(0.48);
  }
  return At;
}
