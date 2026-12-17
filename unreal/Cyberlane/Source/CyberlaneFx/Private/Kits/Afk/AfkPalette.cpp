// AFK colours, rail geometry and key chips from docs/unreal/modules/fx/afk.md, "AfkPalette.cpp".
// Browser references: afkFx/palette.ts (1–50) and afkFx/basicAttack.ts (15–36).
#include "AfkPalette.h"

#include "CyberlaneFxRuntime.h"
#include "CyberlaneFxSparks.h"

namespace CyberlaneAfk {

const FLinearColor Brick = FLinearColor::FromSRGBColor(FColor::FromHex(TEXT("#ff5a3c")));
const FLinearColor KeyWhite = FLinearColor::FromSRGBColor(FColor::FromHex(TEXT("#f2ece4")));

// For a rail "from A to B", the caller places its origin at A and uses Length for its scale and E0.
FCyberlaneAfkLine LineBetween(const FVector& A, const FVector& B) {
  const FVector Delta = B - A;
  const double FlatDistance = Delta.Size2D();
  return {FMath::Atan2(Delta.X, Delta.Y), -FMath::Atan2(Delta.Z, FlatDistance), Delta.Size()};
}

void KeyChips(FCyberlaneFxRuntime& Runtime, const FVector2D& At, float Height, const FVector2D& Dir, int32 Count, float Speed,
              const FLinearColor& Colour) {
  constexpr float CentimetresPerMetre = 100.f;
  constexpr int32 LargestRecipeCount = 12;
  const FVector2D Right(Dir.Y, -Dir.X);
  const FLinearColor Colours[] = {KeyWhite, Brick, Colour};
  const int32 ChipCount = Runtime.ScaledCount(Count);
  TArray<FCyberlaneSparkSpec, TInlineAllocator<LargestRecipeCount>> Chips;
  Chips.Reserve(ChipCount);

  for (int32 Index = 0; Index < ChipCount; ++Index) {
    const float HeightOffset = (FMath::FRand() - 0.3f) * 0.3f;
    const float Side = (FMath::FRand() - 0.5f) * 1.5f;
    const float GroundSpeed = Speed * (0.45f + 0.75f * FMath::FRand());
    const FVector2D GroundVelocity = (Dir + Side * Right) * GroundSpeed;
    const float UpSpeed = 1.2f + 2.6f * FMath::FRand();

    FCyberlaneSparkSpec& Chip = Chips.AddDefaulted_GetRef();
    Chip.Kind = ECyberlaneSpark::Diamond;
    Chip.Origin = FVector(At, Height + HeightOffset * CentimetresPerMetre);
    Chip.Velocity = FVector(GroundVelocity, UpSpeed * CentimetresPerMetre);
    Chip.Colour = Colours[Index % 3];
    Chip.Size = FMath::FRandRange(0.07f, 0.14f) * CentimetresPerMetre;
    Chip.Life = FMath::FRandRange(0.34f, 0.60f);
    Chip.Hdr = 1.6f;
    Chip.Gravity = 9.5f * CentimetresPerMetre;
    Chip.Drag = 1.2f;
    Chip.Spin = (FMath::FRand() - 0.5f) * 14.f;
  }
  Runtime.Sparks().Emit(Chips);
}

}  // namespace CyberlaneAfk
