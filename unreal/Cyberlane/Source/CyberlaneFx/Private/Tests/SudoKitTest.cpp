// SUDO's kit against her sheet (docs/unreal/modules/fx/sudo.md): every beat of the "Files" table is registered for
// the kit `sudo`, the beats her sheet says she does not answer are not, her sixteen pools stand with their counts
// and draw orders, the kit entry carries her numbers, and the helper every beat file draws with turns the sheet's
// axes, scales and looks into an instance the way the run time reads them (run: Build/remote.sh test Cyberlane.Fx).
#include "CyberlaneAbilityRegistry.h"
#include "CyberlaneFxPoolRegistry.h"
#include "CyberlaneKitRegistry.h"
#include "Kits/Sudo/SudoDraw.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace CyberlaneSudoKitTest {
struct FPoolRow {
  const TCHAR* Id;
  int32 Count;
  float Order;
  bool bGroundFade;
};
// fx/sudo.md, "Pools".
constexpr FPoolRow Pools[] = {
    {TEXT("sudo:seals"), 16, 6.45f, true},        {TEXT("sudo:slashes"), 30, 8.7f, false},      {TEXT("sudo:wisps"), 16, 8.7f, false},
    {TEXT("sudo:arcLines"), 24, 8.72f, false},    {TEXT("sudo:fanBlades"), 10, 8.75f, false},   {TEXT("sudo:spirals"), 22, 8.8f, false},
    {TEXT("sudo:domeArcs"), 14, 8.8f, false},     {TEXT("sudo:dashRibbons"), 8, 8.85f, false},  {TEXT("sudo:whips"), 6, 8.88f, false},
    {TEXT("sudo:helices"), 10, 8.98f, false},     {TEXT("sudo:domes"), 10, 8.3f, false},        {TEXT("sudo:columns"), 12, 8.5f, false},
    {TEXT("sudo:spinners"), 30, 8.9f, false},     {TEXT("sudo:lances"), 12, 8.96f, false},      {TEXT("sudo:cornerBrackets"), 6, 9.0f, false},
    {TEXT("sudo:starbursts"), 24, 9.05f, false},
};
// fx/sudo.md, "Files": the beats of the ten beat files.
const TCHAR* const Beats[] = {
    TEXT("basicPrep"),          TEXT("basicWindup"),           TEXT("basicRangedRelease"), TEXT("basicMeleeRelease"),     TEXT("basicHit"),
    TEXT("castLineAnticipation"), TEXT("castLineRelease"),     TEXT("projectile"),         TEXT("castConeAnticipation"),  TEXT("castConeRelease"),
    TEXT("castCircleAnticipation"), TEXT("castCircleRelease"), TEXT("castTargetAnticipation"), TEXT("castTargetRelease"), TEXT("castMoveAnticipation"),
    TEXT("castMoveRelease"),    TEXT("dash"),                  TEXT("castSelfAnticipation"), TEXT("castSelfRelease"),     TEXT("programHit"),
    TEXT("uplinkChannel"),      TEXT("uplinkDepart"),          TEXT("uplinkArrive"),       TEXT("uplinkBreak"),           TEXT("respawn"),
    TEXT("takeHit"),            TEXT("kill"),                  TEXT("death"),
};
// "Not answered by the kit".
const TCHAR* const NotAnswered[] = {TEXT("basicShot"), TEXT("uplinkStart"), TEXT("figure"), TEXT("shotEnd")};
}  // namespace CyberlaneSudoKitTest

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCyberlaneSudoKitTest, "Cyberlane.Fx.Kits.Sudo",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FCyberlaneSudoKitTest::RunTest(const FString&) {
  using namespace CyberlaneSudoKitTest;
  static const FName Sudo(TEXT("sudo"));

  // The kit.
  const FCyberlaneKitEntry* Kit = CyberlaneKitRegistry().Find(Sudo);
  if (!TestNotNull(TEXT("the kit sudo is registered"), Kit)) return false;
  TestEqual(TEXT("accent apricot"), Kit->Accent.ToFColorSRGB().ToHex(), FColor::FromHex(TEXT("ffb482")).ToHex());
  TestEqual(TEXT("the charge sits on the tail's tip"), Kit->PrepSocket, FName(TEXT("spring_tail_end")));
  TestEqual(TEXT("she replaces nothing of the shared effects"), Kit->Replaces.Num(), 0);
  TestEqual(TEXT("the banner's image, below art/"), Kit->CutIn.Art, FString(TEXT("vfx/gen/sudo/cutin_sudo.webp")));
  TestEqual(TEXT("the banner's tag"), Kit->CutIn.Tag, FString(TEXT("SUDO // OVERRIDE")));
  TestEqual(TEXT("the banner's accent is her apricot, not the entry's white"), Kit->CutIn.Accent.ToFColorSRGB().ToHex(), FColor::FromHex(TEXT("ffb482")).ToHex());
  if (TestTrue(TEXT("the kit paces her Uplink's motes"), static_cast<bool>(Kit->MoteInterval))) {
    TestEqual(TEXT("motes below half progress"), Kit->MoteInterval(0.2f, 0.f), 0.075f);
    TestEqual(TEXT("motes from half progress on"), Kit->MoteInterval(0.5f, 0.f), 0.045f);
    TestEqual(TEXT("motes in the last moments"), Kit->MoteInterval(0.9f, 0.1f), 0.022f);
  }

  // The beats.
  for (const TCHAR* Beat : Beats) {
    const FCyberlaneAbilityEntry* Entry = CyberlaneAbilityRegistry().Find(FName(*(FString(TEXT("sudo.")) + Beat)));
    if (!TestNotNull(*FString::Printf(TEXT("sudo.%s is registered"), Beat), Entry)) continue;
    TestEqual(*FString::Printf(TEXT("sudo.%s belongs to the kit sudo"), Beat), Entry->Kit, Sudo);
    TestTrue(*FString::Printf(TEXT("sudo.%s has a function"), Beat), Entry->Play != nullptr);
  }
  for (const TCHAR* Beat : NotAnswered) {
    TestNull(*FString::Printf(TEXT("sudo.%s is not answered"), Beat), CyberlaneAbilityRegistry().Find(FName(*(FString(TEXT("sudo.")) + Beat))));
  }
  const FCyberlaneAbilityEntry* Arrive = CyberlaneAbilityRegistry().Find(TEXT("sudo.uplinkArrive"));
  const FCyberlaneAbilityEntry* Respawn = CyberlaneAbilityRegistry().Find(TEXT("sudo.respawn"));
  TestTrue(TEXT("her re-entry is the arrival's recipe"), Arrive && Respawn && Arrive->Play == Respawn->Play);

  // The pools: registered with the sheet's counts and orders, each with a shape that has triangles.
  for (const FPoolRow& Row : Pools) {
    const FCyberlaneFxPoolEntry* Pool = CyberlaneFxPoolRegistry().Find(Row.Id);
    if (!TestNotNull(*FString::Printf(TEXT("%s is registered"), Row.Id), Pool)) continue;
    TestEqual(*FString::Printf(TEXT("%s: count"), Row.Id), Pool->Count, Row.Count);
    TestEqual(*FString::Printf(TEXT("%s: draw order"), Row.Id), Pool->Order, Row.Order);
    TestEqual(*FString::Printf(TEXT("%s: ground fade"), Row.Id), Pool->bGroundFade, Row.bGroundFade);
    TestTrue(*FString::Printf(TEXT("%s: its shader file is hers"), Row.Id), Pool->Shader.StartsWith(TEXT("Sudo/")));
    FCyberlaneFxShape Shape;
    if (TestTrue(*FString::Printf(TEXT("%s: has a shape"), Row.Id), static_cast<bool>(Pool->Shape))) Pool->Shape(Shape);
    TestTrue(*FString::Printf(TEXT("%s: the shape has triangles and a UV per vertex"), Row.Id),
             Shape.Triangles.Num() >= 3 && Shape.Triangles.Num() % 3 == 0 && Shape.UVs.Num() == Shape.Positions.Num());
    bool bFinite = true;
    for (const FVector3f& Position : Shape.Positions) bFinite = bFinite && !Position.ContainsNaN();
    TestTrue(*FString::Printf(TEXT("%s: every vertex is a number"), Row.Id), bFinite);
  }

  // The helper: the sheet's ground axes for an aim along map +x (east): u = (1, 0), n = (u.y, -u.x) = (0, -1), psi = pi / 2.
  using namespace SudoDraw;
  const FAim East = AimOf(FVector(250.0, 0.0, 40.0));
  TestTrue(TEXT("u is the aim's unit vector on the ground"), East.U.Equals(FVector(1.0, 0.0, 0.0)));
  TestTrue(TEXT("n is (u.y, -u.x)"), East.N.Equals(FVector(0.0, -1.0, 0.0)));
  TestEqual(TEXT("psi = atan2(u.x, u.y)"), East.Yaw, static_cast<double>(UE_HALF_PI), 1e-6);
  const FAim None = AimOf(FVector(0.0, 0.0, 5.0));
  TestTrue(TEXT("an aim without a ground part runs along map +y"), None.U.Equals(FVector(0.0, 1.0, 0.0)) && FMath::IsNearlyZero(None.Yaw));
  TestTrue(TEXT("dir(psi) is u"), Dir(East.Yaw).Equals(East.U, 1e-6));
  TestTrue(TEXT("a sheet's scale (x, y up, z forward) in metres is (x, z, y) in centimetres"), Size(1.0, 2.0, 3.0).Equals(FVector(100.0, 300.0, 200.0)));
  TestTrue(TEXT("a height above the road"), AtHeight(FVector(10.0, 20.0, 999.0), 1.3).Equals(FVector(10.0, 20.0, 130.0)));

  FCyberlaneFxBeat Beat;
  Beat.Team = FLinearColor(0.1f, 0.2f, 0.3f);
  const FCyberlaneFxMesh Plain = Piece(Pool::Lances, Beat, 0.2f, FVector::ZeroVector, Size(1.0, 1.0, 1.0));
  TestTrue(TEXT("a piece has the sheet's defaults"), Plain.Ease == 2.2f && Plain.Intensity == 1.8f && Plain.Mode == 0.f && Plain.P1 == 0.f && Plain.Team == Beat.Team && Plain.Accent == Apricot());
  // A ring that grows keeps round (Fx.md 9) and keeps its thickness.
  const FCyberlaneFxMesh Grown = Ring(Beat, 0.3f, FVector::ZeroVector, 0.5, 1.25);
  TestTrue(TEXT("a ring starts round"), Grown.Scale0.Equals(FVector(50.0)));
  TestTrue(TEXT("a ring ends round, at the thickness it began with"), Grown.Scale1.IsSet() && Grown.Scale1->Equals(FVector(125.0, 125.0, 50.0)));
  // A seal's look is the instance's P1: the run time puts the ground fade where Mode is.
  const FCyberlaneFxMesh Crater = SealOn(Beat, Seal::Crater, 1.3f, FVector(100.0, 200.0, 0.0), 0.095, 2.0, 2.1);
  TestTrue(TEXT("a seal lies at its height on the road"), Crater.At.Equals(FVector(100.0, 200.0, 9.5)));
  TestTrue(TEXT("a seal's look travels in P1"), Crater.P1 == Seal::Crater && Crater.Mode == 0.f && Crater.Pool == Pool::Seals);
  TestTrue(TEXT("a seal's radius is its scale on the road"), Crater.Scale0.Equals(FVector(200.0, 200.0, 100.0)) && Crater.Scale1.IsSet() && Crater.Scale1->Equals(FVector(210.0, 210.0, 100.0)));
  // Tags: two pieces of one unit differ, two units of one piece differ, and none is 0 (0 means no tag).
  TestTrue(TEXT("tags tell pieces and units apart"), Tag(1, 7) != Tag(2, 7) && Tag(1, 7) != Tag(1, 8) && Tag(1, 0) != 0 && Tag(5, 4107) != Tag(6, 7));

  // A spark with its kind's defaults, in the engine's units.
  const FCyberlaneSparkSpec Streak = Spark(ECyberlaneSpark::Streak, FVector::ZeroVector, FVector::ZeroVector, Beat.Team, 0.08, 0.26f, 1.6f);
  TestTrue(TEXT("a streak: 8 cm, gravity 7.5 m/s2, drag 2.6, stretch 3.8"), Streak.Size == 8.f && Streak.Gravity == 750.f && Streak.Drag == 2.6f && Streak.Stretch == 3.8f);
  TestEqual(TEXT("a diamond is not stretched"), Spark(ECyberlaneSpark::Diamond, FVector::ZeroVector, FVector::ZeroVector, Beat.Team, 0.1, 0.3f, 1.6f).Stretch, 1.f);
  return true;
}

#endif
