// Body facing and turn rate from Figures.md section 4.6 (Anim/Facing).
// Browser reference: packages/client/src/game/units.ts, lines 675-687 and 838-849.
#include "Facing.h"

float CyberlaneTurnRate(FName Figure, bool bUplink) {
  static const FName Halo("halo"), Oma("oma");
  if (bUplink && Figure == Halo) return 5.5f;
  if (bUplink && Figure == Oma) return 6.f;
  return 14.f;
}

float CyberlaneTurnYaw(float YawDegrees, float TargetDegrees, float DeltaSeconds, float TurnRate) {
  if (TurnRate <= 0.f) return TargetDegrees;
  const float Difference = FMath::FindDeltaAngleDegrees(YawDegrees, TargetDegrees);
  return YawDegrees + Difference * FMath::Clamp(DeltaSeconds * TurnRate, 0.f, 1.f);
}
