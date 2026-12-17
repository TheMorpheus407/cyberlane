// VOLTY's kit against his sheet (docs/unreal/modules/fx/volty.md): every beat of the "Files" table is registered
// for the kit `volty`, the beats he does not answer are not, his three pools stand with their counts, draw orders
// and unit shapes, the kit entry carries his numbers, and the helper every beat file draws with reads a beat in
// the sheet's axes and units (run: Build/remote.sh test Cyberlane.Fx).
#include "CyberlaneAbilityRegistry.h"
#include "CyberlaneFxPoolRegistry.h"
#include "CyberlaneKitRegistry.h"
#include "Kits/Volty/VoltyFizz.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace VoltyKitTest {
struct FPoolRow {
  const TCHAR* Id;
  int32 Count;
  float Order;
  const TCHAR* Shader;
  /** The unit shape's extent: side from -HalfSide to HalfSide, forward from Back to Front. */
  float HalfSide, Back, Front;
};
// fx/volty.md, "Pools".
constexpr FPoolRow Pools[] = {
    {TEXT("volty:sheets"), 14, 6.5f, TEXT("Volty/Sheets"), 1.f, -1.f, 1.f},
    {TEXT("volty:bolts"), 22, 8.9f, TEXT("Volty/Bolts"), 0.5f, 0.f, 1.f},
    {TEXT("volty:marks"), 26, 9.05f, TEXT("Volty/Marks"), 1.f, -1.f, 1.f},
};
// fx/volty.md, "Files".
const TCHAR* const Beats[] = {
    TEXT("basicPrep"),           TEXT("basicRangedRelease"),     TEXT("basicMeleeRelease"),  TEXT("basicHit"),
    TEXT("castLineAnticipation"), TEXT("castLineRelease"),       TEXT("castConeAnticipation"), TEXT("castConeRelease"),
    TEXT("castCircleAnticipation"), TEXT("castCircleRelease"),   TEXT("castTargetAnticipation"), TEXT("castTargetRelease"),
    TEXT("castMoveAnticipation"), TEXT("castMoveRelease"),       TEXT("dash"),               TEXT("castSelfAnticipation"),
    TEXT("castSelfRelease"),     TEXT("projectile"),             TEXT("programHit"),         TEXT("takeHit"),
    TEXT("kill"),                TEXT("death"),                  TEXT("respawn"),            TEXT("uplinkChannel"),
    TEXT("uplinkBreak"),         TEXT("uplinkDepart"),           TEXT("uplinkArrive"),
};
// His clips carry the wind-up, the shared bolt flies, he has no per-frame piece; Fx.md 9: a channel's start draws nothing.
const TCHAR* const NotAnswered[] = {TEXT("basicWindup"), TEXT("basicShot"), TEXT("shotEnd"), TEXT("figure"), TEXT("uplinkStart")};
}  // namespace VoltyKitTest

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCyberlaneVoltyKitTest, "Cyberlane.Fx.Kits.Volty",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FCyberlaneVoltyKitTest::RunTest(const FString&) {
  using namespace VoltyKitTest;
  static const FName Volty(TEXT("volty"));

  // The kit.
  const FCyberlaneKitEntry* Kit = CyberlaneKitRegistry().Find(Volty);
  if (!TestNotNull(TEXT("the kit volty is registered"), Kit)) return false;
  TestEqual(TEXT("accent pale lime"), Kit->Accent.ToFColorSRGB().ToHex(), FColor::FromHex(TEXT("ecffa8")).ToHex());
  TestEqual(TEXT("the charge sits in the can's mouth"), Kit->PrepSocket, FName(TEXT("socket_hand_r")));
  TestEqual(TEXT("he replaces nothing of the shared effects"), Kit->Replaces.Num(), 0);
  TestEqual(TEXT("the banner's image, below art/"), Kit->CutIn.Art, FString(TEXT("vfx/gen/volty/cutin_volty.webp")));
  TestEqual(TEXT("the banner's tag"), Kit->CutIn.Tag, FString(TEXT("VOLTY // POWERED BY HIGGSFIELD")));
  TestEqual(TEXT("the banner's accent is the sponsor's lime"), Kit->CutIn.Accent.ToFColorSRGB().ToHex(), FColor::FromHex(TEXT("D1FE17")).ToHex());
  if (TestTrue(TEXT("the kit paces his Uplink's fizz"), static_cast<bool>(Kit->MoteInterval))) {
    TestEqual(TEXT("fizz below half progress"), Kit->MoteInterval(0.2f, 0.f), 0.11f);
    TestEqual(TEXT("fizz from half progress on"), Kit->MoteInterval(0.5f, 0.f), 0.06f);
    TestEqual(TEXT("fizz in the last moments"), Kit->MoteInterval(0.9f, 0.1f), 0.03f);
  }

  // The beats.
  for (const TCHAR* Beat : Beats) {
    const FCyberlaneAbilityEntry* Entry = CyberlaneAbilityRegistry().Find(FName(*(FString(TEXT("volty.")) + Beat)));
    if (!TestNotNull(*FString::Printf(TEXT("volty.%s is registered"), Beat), Entry)) continue;
    TestEqual(*FString::Printf(TEXT("volty.%s belongs to the kit volty"), Beat), Entry->Kit, Volty);
    TestTrue(*FString::Printf(TEXT("volty.%s has a function"), Beat), Entry->Play != nullptr);
  }
  for (const TCHAR* Beat : NotAnswered) {
    TestNull(*FString::Printf(TEXT("volty.%s is not answered"), Beat), CyberlaneAbilityRegistry().Find(FName(*(FString(TEXT("volty.")) + Beat))));
  }
  const FCyberlaneAbilityEntry* Arrive = CyberlaneAbilityRegistry().Find(TEXT("volty.uplinkArrive"));
  const FCyberlaneAbilityEntry* Respawn = CyberlaneAbilityRegistry().Find(TEXT("volty.respawn"));
  TestTrue(TEXT("his re-entry is the arrival's recipe"), Arrive && Respawn && Arrive->Play == Respawn->Play);

  // The pools: the sheet's counts, orders and unit shapes, lying flat.
  for (const FPoolRow& Row : Pools) {
    const FCyberlaneFxPoolEntry* Pool = CyberlaneFxPoolRegistry().Find(Row.Id);
    if (!TestNotNull(*FString::Printf(TEXT("%s is registered"), Row.Id), Pool)) continue;
    TestEqual(*FString::Printf(TEXT("%s: count"), Row.Id), Pool->Count, Row.Count);
    TestEqual(*FString::Printf(TEXT("%s: draw order"), Row.Id), Pool->Order, Row.Order);
    TestFalse(*FString::Printf(TEXT("%s: no ground fade"), Row.Id), Pool->bGroundFade);
    TestEqual(*FString::Printf(TEXT("%s: shader file"), Row.Id), Pool->Shader, FString(Row.Shader));
    FCyberlaneFxShape Shape;
    if (TestTrue(*FString::Printf(TEXT("%s: has a shape"), Row.Id), static_cast<bool>(Pool->Shape))) Pool->Shape(Shape);
    TestTrue(*FString::Printf(TEXT("%s: a quad with a UV per vertex"), Row.Id), Shape.Positions.Num() == 4 && Shape.UVs.Num() == 4 && Shape.Triangles.Num() == 6);
    FBox3f Bounds(ForceInit);
    for (const FVector3f& Position : Shape.Positions) Bounds += Position;
    TestTrue(*FString::Printf(TEXT("%s: the unit shape's extent"), Row.Id),
             Shape.Positions.Num() == 4 && Bounds.Min.Equals(FVector3f(-Row.HalfSide, Row.Back, 0.f)) && Bounds.Max.Equals(FVector3f(Row.HalfSide, Row.Front, 0.f)));
  }

  // The helper: the sheet's ground axes for an aim along map +x (east): u = (1, 0), n = (u.y, -u.x) = (0, -1), yaw = pi / 2.
  using namespace VoltyFizz;
  const FAim East = AimOf(FVector(250.0, 0.0, 40.0));
  TestTrue(TEXT("u is the aim's unit vector on the ground"), East.U.Equals(FVector2D(1.0, 0.0)));
  TestTrue(TEXT("n is (u.y, -u.x)"), East.N.Equals(FVector2D(0.0, -1.0)));
  TestEqual(TEXT("yaw = atan2(u.x, u.y)"), East.Yaw, static_cast<double>(UE_HALF_PI), 1e-6);
  const FAim None = AimOf(FVector(0.0, 0.0, 5.0));
  TestTrue(TEXT("an aim without a ground part runs along map +y"), None.U.Equals(FVector2D(0.0, 1.0)) && FMath::IsNearlyZero(None.Yaw));
  TestTrue(TEXT("dir(yaw) is u"), Dir(East.Yaw).Equals(East.U, 1e-6));
  TestTrue(TEXT("a beat's place in map metres"), Road(FVector(250.0, -120.0, 140.0)).Equals(FVector2D(2.5, -1.2)));
  TestEqual(TEXT("a beat's height in metres"), HeightOf(FVector(250.0, -120.0, 140.0)), 1.4, 1e-9);
  TestEqual(TEXT("a beat's length in metres"), Metres(450.f), 4.5, 1e-6);
  // Tags: two pieces of one unit differ, two units of one piece differ, and none is 0 (0 means no tag).
  TestTrue(TEXT("tags tell pieces and units apart"),
           Tag(EHeld::Uplink, 7) != Tag(EHeld::UplinkBolt, 7) && Tag(EHeld::Uplink, 7) != Tag(EHeld::Uplink, 8) && Tag(EHeld::Prep, 0) != 0 &&
               Tag(EHeld::Shot, 4107) != Tag(EHeld::UplinkBolt, 4107));
  return true;
}

#endif
