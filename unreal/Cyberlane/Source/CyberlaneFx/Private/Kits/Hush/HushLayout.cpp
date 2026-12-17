// HUSH ground layout and strike weights, from docs/unreal/modules/fx/hush.md,
// section HushLayout.cpp. Browser reference: packages/client/src/game/hushFx/layout.ts:5-115.
#include "HushLayout.h"

namespace CyberlaneHushLayout {

FCyberlaneHushAim AimOf(double Dx, double Dy) {
  const FVector2D Direction(Dx, Dy);
  const double Length = Direction.Size();
  const FVector2D U = Length < 1e-6 ? FVector2D(1, 0) : Direction / Length;
  return {U, FVector2D(U.Y, -U.X), FMath::Atan2(U.X, U.Y)};
}

double YawAlong(double DirX, double DirY) {
  return FMath::Atan2(-DirY, DirX);
}

TStaticArray<FVector2D, 5> FlameRow(FVector2D Centre, FVector2D Axis, double Spacing) {
  const double Length = Axis.Size();
  if (Length > 0) {
    Axis /= Length;
  }
  TStaticArray<FVector2D, 5> Points;
  for (int32 I = 0; I < 5; ++I) {
    Points[I] = Centre + Axis * ((I - 2) * Spacing);
  }
  return Points;
}

float FlameTurn(int32 I, ECyberlaneHushFlameOrder Order) {
  switch (Order) {
    case ECyberlaneHushFlameOrder::InOrder:
      return I / 4.f;
    case ECyberlaneHushFlameOrder::OutsideIn:
      return 1.f - FMath::Abs(I - 2) / 2.f;
    case ECyberlaneHushFlameOrder::Together:
    default:
      return 0.f;
  }
}

int32 LitCount(float Progress) {
  return FMath::Min(5, 1 + FMath::FloorToInt(5 * FMath::Clamp(Progress, 0.f, 1.f)));
}

FCyberlaneHushStrikeWeight StrikeWeight(int32 Combo, bool bMelee) {
  constexpr float MillisecondsPerSecond = 1000.f;
  static constexpr FCyberlaneHushStrikeWeight Ranged[] = {
      {false, 1.00f, 3, 0.045f, 30 / MillisecondsPerSecond},
      {false, 1.08f, 4, 0.045f, 30 / MillisecondsPerSecond},
      {true, 1.35f, 5, 0.08f, 55 / MillisecondsPerSecond},
  };
  static constexpr FCyberlaneHushStrikeWeight Melee[] = {
      {false, 1.0f, 4, 0.f, 45 / MillisecondsPerSecond},
      {true, 1.3f, 5, 0.f, 60 / MillisecondsPerSecond},
  };
  const int32 Period = bMelee ? 2 : 3;
  const int32 Step = ((Combo % Period) + Period) % Period;
  return bMelee ? Melee[Step] : Ranged[Step];
}

TArray<double> Procession(double Length, double Pitch) {
  constexpr double First = 1.1;
  if (!ensure(Pitch > 0)) {
    return {};
  }
  const int32 Count = 1 + FMath::FloorToInt((FMath::Max(Length, First) - First) / Pitch);
  TArray<double> Distances;
  Distances.Reserve(Count);
  for (int32 I = 0; I < Count; ++I) {
    Distances.Add(First + Pitch * I);
  }
  return Distances;
}

double WakeSlabHeight(int32 I) {
  return FMath::Max(0.9, 2.1 - 0.3 * (((I % 5) + 5) % 5));
}

FCyberlaneHushLeafSwing LeafSwing(double AimYaw, double Half, int32 Side) {
  const double Along = AimYaw - UE_DOUBLE_PI / 2;
  return {Along - 0.14 * Side, Along + Side * Half};
}

TArray<FVector2D> RimPoints(FVector2D Centre, double R, int32 Count) {
  TArray<FVector2D> Points;
  Points.Reserve(FMath::Max(0, Count));
  for (int32 I = 0; I < Count; ++I) {
    const double Angle = -UE_DOUBLE_PI / 2 + 2 * UE_DOUBLE_PI * I / Count;
    Points.Add(Centre + FVector2D(FMath::Cos(Angle), FMath::Sin(Angle)) * R);
  }
  return Points;
}

}  // namespace CyberlaneHushLayout
