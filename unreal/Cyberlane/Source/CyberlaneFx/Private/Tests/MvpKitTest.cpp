// MVP's kit against her sheet (docs/unreal/modules/fx/mvp.md): every beat of the "Files" table is registered for
// the kit `mvp`, the beats she does not answer are not, her four pools stand with their counts, draw orders and
// unit shapes, the kit entry carries her numbers, and the helper every beat file draws with reads a beat in the
// sheet's axes and units (run: Build/remote.sh test Cyberlane.Fx).
#include "CyberlaneAbilityRegistry.h"
#include "CyberlaneFxPoolRegistry.h"
#include "CyberlaneKitRegistry.h"
#include "Kits/Mvp/MvpDraw.h"
#include "Kits/Mvp/MvpStage.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace MvpKitTest {
struct FPoolRow {
  const TCHAR* Id;
  int32 Count;
  float Order;
  const TCHAR* Shader;
  int32 Vertices;
  /** The unit shape's extent: side from -HalfSide to HalfSide, forward from Back to Front. */
  float HalfSide, Back, Front;
};
// fx/mvp.md, "Pools": 98 instances.
constexpr FPoolRow Pools[] = {
    {TEXT("mvp:seals"), 14, 6.5f, TEXT("Mvp/Seals"), 4, 1.f, -1.f, 1.f},
    {TEXT("mvp:rings"), 16, 8.7f, TEXT("Mvp/Rings"), 194, 1.f, -1.f, 1.f},
    {TEXT("mvp:racks"), 40, 8.85f, TEXT("Mvp/Racks"), 4, 0.5f, 0.f, 1.f},
    {TEXT("mvp:gears"), 28, 9.0f, TEXT("Mvp/Gears"), 4, 1.f, -1.f, 1.f},
};
// fx/mvp.md, "Files".
const TCHAR* const Beats[] = {
    TEXT("basicPrep"),            TEXT("basicWindup"),          TEXT("basicRangedRelease"),     TEXT("basicMeleeRelease"),
    TEXT("basicHit"),             TEXT("castLineAnticipation"), TEXT("castLineRelease"),        TEXT("castConeAnticipation"),
    TEXT("castConeRelease"),      TEXT("castCircleAnticipation"), TEXT("castCircleRelease"),    TEXT("castTargetAnticipation"),
    TEXT("castTargetRelease"),    TEXT("projectile"),           TEXT("programHit"),             TEXT("castSelfAnticipation"),
    TEXT("castSelfRelease"),      TEXT("castMoveAnticipation"), TEXT("castMoveRelease"),        TEXT("dash"),
    TEXT("takeHit"),              TEXT("kill"),                 TEXT("death"),                  TEXT("uplinkChannel"),
    TEXT("uplinkBreak"),          TEXT("uplinkDepart"),         TEXT("uplinkArrive"),           TEXT("respawn"),
};
// The shared gear bolt flies for her and she has no per-frame piece.
const TCHAR* const NotAnswered[] = {TEXT("basicShot"), TEXT("shotEnd"), TEXT("figure")};
}  // namespace MvpKitTest

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCyberlaneMvpKitTest, "Cyberlane.Fx.Kits.Mvp",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FCyberlaneMvpKitTest::RunTest(const FString&) {
  using namespace MvpKitTest;
  static const FName Mvp(TEXT("mvp"));

  // The kit.
  const FCyberlaneKitEntry* Kit = CyberlaneKitRegistry().Find(Mvp);
  if (!TestNotNull(TEXT("the kit mvp is registered"), Kit)) return false;
  TestEqual(TEXT("accent brass"), Kit->Accent.ToFColorSRGB().ToHex(), FColor::FromHex(TEXT("ebc76a")).ToHex());
  TestEqual(TEXT("the ratchet sits on her right hand"), Kit->PrepSocket, FName(TEXT("socket_hand_r")));
  TestEqual(TEXT("she replaces nothing of the shared effects"), Kit->Replaces.Num(), 0);
  TestEqual(TEXT("the banner's image, below art/"), Kit->CutIn.Art, FString(TEXT("vfx/gen/mvp/cutin_mvp.webp")));
  TestEqual(TEXT("the banner's tag"), Kit->CutIn.Tag, FString(TEXT("MVP // LIVE DEMO")));
  if (TestTrue(TEXT("the kit paces her Uplink's motes"), static_cast<bool>(Kit->MoteInterval))) {
    TestEqual(TEXT("motes below half progress"), Kit->MoteInterval(0.2f, 0.f), 0.22f);
    TestEqual(TEXT("motes from half progress on"), Kit->MoteInterval(0.5f, 0.f), 0.13f);
    TestEqual(TEXT("motes in the last moments"), Kit->MoteInterval(0.9f, 0.1f), 0.05f);
  }

  // The beats.
  for (const TCHAR* Beat : Beats) {
    const FCyberlaneAbilityEntry* Entry = CyberlaneAbilityRegistry().Find(FName(*(FString(TEXT("mvp.")) + Beat)));
    if (!TestNotNull(*FString::Printf(TEXT("mvp.%s is registered"), Beat), Entry)) continue;
    TestEqual(*FString::Printf(TEXT("mvp.%s belongs to the kit mvp"), Beat), Entry->Kit, Mvp);
    TestTrue(*FString::Printf(TEXT("mvp.%s has a function"), Beat), Entry->Play != nullptr);
  }
  for (const TCHAR* Beat : NotAnswered) {
    TestNull(*FString::Printf(TEXT("mvp.%s is not answered"), Beat), CyberlaneAbilityRegistry().Find(FName(*(FString(TEXT("mvp.")) + Beat))));
  }
  const FCyberlaneAbilityEntry* Arrive = CyberlaneAbilityRegistry().Find(TEXT("mvp.uplinkArrive"));
  const FCyberlaneAbilityEntry* Respawn = CyberlaneAbilityRegistry().Find(TEXT("mvp.respawn"));
  TestTrue(TEXT("her re-entry is the arrival's recipe"), Arrive && Respawn && Arrive->Play == Respawn->Play);
  const FCyberlaneAbilityEntry* SelfAnticipation = CyberlaneAbilityRegistry().Find(TEXT("mvp.castSelfAnticipation"));
  const FCyberlaneAbilityEntry* SelfRelease = CyberlaneAbilityRegistry().Find(TEXT("mvp.castSelfRelease"));
  TestTrue(TEXT("the self cast is the two recipes of MvpStage.h, which every ultimate plays"),
           SelfAnticipation && SelfRelease && SelfAnticipation->Play == &CyberlaneMvpSelfAnticipation && SelfRelease->Play == &CyberlaneMvpSelfRelease);

  // The pools: the sheet's counts, orders and unit shapes, lying flat.
  int32 Instances = 0;
  for (const FPoolRow& Row : Pools) {
    const FCyberlaneFxPoolEntry* Pool = CyberlaneFxPoolRegistry().Find(Row.Id);
    if (!TestNotNull(*FString::Printf(TEXT("%s is registered"), Row.Id), Pool)) continue;
    Instances += Pool->Count;
    TestEqual(*FString::Printf(TEXT("%s: count"), Row.Id), Pool->Count, Row.Count);
    TestEqual(*FString::Printf(TEXT("%s: draw order"), Row.Id), Pool->Order, Row.Order);
    TestFalse(*FString::Printf(TEXT("%s: no ground fade (each shader fades itself)"), Row.Id), Pool->bGroundFade);
    TestEqual(*FString::Printf(TEXT("%s: shader file"), Row.Id), Pool->Shader, FString(Row.Shader));
    FCyberlaneFxShape Shape;
    if (TestTrue(*FString::Printf(TEXT("%s: has a shape"), Row.Id), static_cast<bool>(Pool->Shape))) Pool->Shape(Shape);
    TestTrue(*FString::Printf(TEXT("%s: a UV per vertex"), Row.Id), Shape.Positions.Num() == Row.Vertices && Shape.UVs.Num() == Row.Vertices);
    FBox3f Bounds(ForceInit);
    for (const FVector3f& Position : Shape.Positions) Bounds += Position;
    TestTrue(*FString::Printf(TEXT("%s: the unit shape's extent"), Row.Id),
             Shape.Positions.Num() > 0 && Bounds.Min.Equals(FVector3f(-Row.HalfSide, Row.Back, 0.f), 1e-4f) && Bounds.Max.Equals(FVector3f(Row.HalfSide, Row.Front, 0.f), 1e-4f));
  }
  TestEqual(TEXT("four pools, 98 instances"), Instances, 98);

  // The helper: the sheet's ground axes for an aim along map +x (east): u = (1, 0), n = (u.y, -u.x) = (0, -1), yaw = pi / 2.
  using namespace CyberlaneMvp;
  const FMvpAim East = AimOf(FVector(250.0, 0.0, 40.0));
  TestTrue(TEXT("u is the aim's unit vector on the ground"), East.U.Equals(FVector2D(1.0, 0.0)));
  TestTrue(TEXT("n is (u.y, -u.x)"), East.N.Equals(FVector2D(0.0, -1.0)));
  TestEqual(TEXT("yaw = atan2(u.x, u.y)"), East.Yaw, UE_HALF_PI, 1e-6f);
  const FMvpAim None = AimOf(FVector(0.0, 0.0, 5.0));
  TestTrue(TEXT("an aim without a ground part runs along map +y"), None.U.Equals(FVector2D(0.0, 1.0)) && FMath::IsNearlyZero(None.Yaw));
  TestTrue(TEXT("a beat's place in map metres"), Road(FVector(250.0, -120.0, 140.0)).Equals(FVector2D(2.5, -1.2)));
  TestEqual(TEXT("a beat's height in metres"), HeightOf(FVector(250.0, -120.0, 140.0)), 1.4, 1e-9);
  TestEqual(TEXT("a beat's length in metres"), Metres(450.f), 4.5, 1e-6);
  TestTrue(TEXT("a point at an angle: centre + r (sin a, cos a)"), Around(FVector2D(1.0, 2.0), UE_HALF_PI, 3.0).Equals(FVector2D(4.0, 2.0), 1e-6));
  // Tags: two pieces of one unit differ, two units of one piece differ, and none is 0 (0 means no tag).
  TestTrue(TEXT("tags tell pieces and units apart"),
           Tag(EMvpHeld::UplinkDisc, 7) != Tag(EMvpHeld::UplinkKey, 7) && Tag(EMvpHeld::Prep, 7) != Tag(EMvpHeld::Prep, 8) && Tag(EMvpHeld::Prep, 0) != 0 &&
               Tag(EMvpHeld::Shot, 5007) != Tag(EMvpHeld::Prep, 7) && Tag(EMvpHeld::Dash, 9007) != Tag(EMvpHeld::Prep, 7));
  return true;
}

#endif
