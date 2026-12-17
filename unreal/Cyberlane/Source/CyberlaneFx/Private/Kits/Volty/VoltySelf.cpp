// VOLTY's self cast and his ultimate: the can is shaken until it blows. From the key press the emblem under him
// stands on the road and bubbles climb; on the release the lid pops at the exact radius, bolts run out along the
// road and stand at its rim, and the fizz goes up. The ultimate is the same picture at full size.
// docs/unreal/modules/fx/volty.md, "VoltySelf.cpp" (values written "self / ultimate").
// Browser reference: voltyFx/selfFx.ts:1-47.
#include "Kits/Volty/VoltySelf.h"
#include "CyberlaneAbilityRegistry.h"
#include "Kits/Volty/VoltyFizz.h"

namespace VoltySelf {
/** Above the crest of a star-jumping VOLTY, metres. */
constexpr double Overhead = 2.75;
}  // namespace VoltySelf

void CyberlaneVoltySelfAnticipation(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& Beat) {
  using namespace VoltyFizz;
  const FVector2D O = Road(Beat.Origin);
  const bool bUltimate = Beat.bUltimate;
  const float W = Beat.Windup;
  const float Life = W + 0.1f;

  Sheet(Fx, Beat.Team, Life, O, bUltimate ? 1.9 : 1.5, Sheets::Emblem, {.Ex0 = Sheets::EmblemFull, .Intensity = 1.0f});
  for (int32 Index = 0; Index < (bUltimate ? 4 : 2); ++Index) {
    const double Angle = Index / 4.0 * UE_DOUBLE_TWO_PI + 0.6;
    Mark(Fx, Beat.Team, Life, O + 0.8 * FVector2D(FMath::Cos(Angle), FMath::Sin(Angle)), 0.6, 0.4, Marks::Bubbles,
         {.Rise = 1.4, .Seed = static_cast<float>(Index + 11), .Delay = 0.03 * Index});
  }
  Light(Fx, Spark(), O, 1.2, bUltimate ? 3.4 : 2.8, bUltimate ? 1.2f : 0.9f, Life + 0.1f, 0.8f * W, 3);
}

void CyberlaneVoltySelfRelease(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& Beat) {
  using namespace VoltyFizz;
  const FVector2D O = Road(Beat.Origin);
  const bool bUltimate = Beat.bUltimate;
  const double Radius = FMath::Max(2.8, Beat.Radius > 0.f ? Metres(Beat.Radius) : 3.0);
  const int32 RoadBolts = bUltimate ? 8 : 5;

  Kick(Fx, Beat, FVector2D(0.0, 1.0), bUltimate ? 6.5f : 4.5f, bUltimate ? 160.f : 120.f);
  Sheet(Fx, Beat.Team, bUltimate ? 1.1f : 0.7f, O, Radius, Sheets::Lid, {.Flag = 1.f, .Intensity = bUltimate ? 1.45f : 1.25f});
  Sheet(Fx, Beat.Team, 0.5f, O, 0.7 * Radius, Sheets::Shock, {.Delay = 0.08});
  for (int32 Index = 0; Index < RoadBolts; ++Index) {
    const FVector2D D = Dir(Index * UE_DOUBLE_TWO_PI / RoadBolts + 0.3);
    // Out along the road to the rim, then up at the rim: the area's edge is where the bolts stand.
    Bolt(Fx, Beat.Team, 0.3f, O + 0.6 * D, O + 0.98 * Radius * D, 0.5, 0.8, Bolts::Lightning, {.bTravels = true, .Delay = 0.012 * Index});
    if (bUltimate || Index % 2 == 0) {
      StandingBolt(Fx, Beat.Team, 0.26f, O + 0.96 * Radius * D, 0.1, bUltimate ? 2.1 : 1.6, 0.5, Bolts::Lightning, true, 0.1 + 0.012 * Index);
    }
  }
  Mark(Fx, Beat.Team, 0.3f, O, 1.3, bUltimate ? 1.2 : 0.9, Marks::Pop, {.Grow = 1.6f});
  Mark(Fx, Beat.Team, bUltimate ? 1.0f : 0.6f, O, VoltySelf::Overhead, bUltimate ? 0.62 : 0.42, Marks::Bolt, {.Rise = 0.25, .Intensity = 1.4f, .Delay = 0.05});
  FRandomStream& Random = Fx.Random();
  for (int32 Index = 0; Index < (bUltimate ? 6 : 3); ++Index) {
    const double Angle = Random.FRand() * UE_DOUBLE_TWO_PI;
    const double Distance = Radius * (0.3 + 0.55 * Random.FRand());
    Mark(Fx, Beat.Team, 0.8f, O + Distance * FVector2D(FMath::Cos(Angle), FMath::Sin(Angle)), 0.7, 0.5, Marks::Bubbles,
         {.Rise = 1.3, .Seed = static_cast<float>(Index + 20), .Delay = 0.05 + 0.04 * Index});
  }
  Fizz(Fx, O, 0.6, 0.6 * Radius, bUltimate ? 30 : 18, Beat.Team, 2.6f);
  Flare(Fx, O, 1.3, bUltimate ? 2.0 : 1.4, 0.14f, 2.6f);
  Light(Fx, Spark(), O, 1.3, Radius + 2.5, bUltimate ? 3.0f : 2.2f, bUltimate ? 0.7f : 0.45f, 0.015f, 5);
  Light(Fx, Beat.Team, O, 0.4, Radius + 1.5, 1.5f, 0.6f, 0.03f, 3, 0.06);
}

CYBERLANE_REGISTER(Ability, VoltySelf) {
  static const FName Kit(TEXT("volty"));
  Registry.Add(TEXT("volty.castSelfAnticipation"), FCyberlaneAbilityEntry{Kit, &CyberlaneVoltySelfAnticipation});
  Registry.Add(TEXT("volty.castSelfRelease"), FCyberlaneAbilityEntry{Kit, &CyberlaneVoltySelfRelease});
}
