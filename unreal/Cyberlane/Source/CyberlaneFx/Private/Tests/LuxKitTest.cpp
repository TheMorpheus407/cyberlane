// LUX's kit against her sheet (docs/unreal/modules/fx/lux.md): every beat of the "Files" table is registered for the
// kit `lux`, the beats her sheet says she does not answer are not, her seven pools stand with their counts and draw
// orders, the kit entry carries her numbers, and the helper every beat file draws with turns the sheet's axes,
// scales and looks into an instance the way the run time reads them (run: Build/remote.sh test Cyberlane.Fx).
#include "CyberlaneAbilityRegistry.h"
#include "CyberlaneFxPoolRegistry.h"
#include "CyberlaneKitRegistry.h"
#include "Kits/Lux/LuxDraw.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace CyberlaneLuxKitTest {
struct FPoolRow {
  const TCHAR* Id;
  int32 Count;
  float Order;
  bool bGroundFade;
};
// fx/lux.md, "Pools".
constexpr FPoolRow Pools[] = {
    {TEXT("lux:ground"), 10, 6.45f, true},   {TEXT("lux:flatGlyphs"), 18, 6.5f, false}, {TEXT("lux:cones"), 10, 8.4f, false}, {TEXT("lux:blades"), 10, 8.45f, false},
    {TEXT("lux:ribbons"), 10, 8.75f, false}, {TEXT("lux:beams"), 8, 8.95f, false},      {TEXT("lux:glyphs"), 30, 9.0f, false},
};
// fx/lux.md, "Files": the beats of the eleven beat files, and `shotEnd`, by which the dispatch tells her a shot is gone.
const TCHAR* const Beats[] = {
    TEXT("basicPrep"),        TEXT("basicWindup"),          TEXT("basicRangedRelease"),     TEXT("basicMeleeRelease"),  TEXT("basicHit"),
    TEXT("castLineAnticipation"), TEXT("castLineRelease"),  TEXT("projectile"),             TEXT("shotEnd"),            TEXT("castConeAnticipation"),
    TEXT("castConeRelease"),  TEXT("castCircleAnticipation"), TEXT("castCircleRelease"),    TEXT("castTargetAnticipation"), TEXT("castTargetRelease"),
    TEXT("castSelfAnticipation"), TEXT("castSelfRelease"),  TEXT("castMoveAnticipation"),   TEXT("castMoveRelease"),    TEXT("dash"),
    TEXT("programHit"),       TEXT("uplinkChannel"),        TEXT("uplinkDepart"),           TEXT("uplinkArrive"),       TEXT("uplinkBreak"),
    TEXT("respawn"),          TEXT("takeHit"),              TEXT("kill"),                   TEXT("death"),              TEXT("figure"),
};
// "Not answered by the kit".
const TCHAR* const NotAnswered[] = {TEXT("basicShot"), TEXT("uplinkStart")};
}  // namespace CyberlaneLuxKitTest

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCyberlaneLuxKitTest, "Cyberlane.Fx.Kits.Lux",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FCyberlaneLuxKitTest::RunTest(const FString&) {
  using namespace CyberlaneLuxKitTest;
  static const FName Lux(TEXT("lux"));

  // The kit.
  const FCyberlaneKitEntry* Kit = CyberlaneKitRegistry().Find(Lux);
  if (!TestNotNull(TEXT("the kit lux is registered"), Kit)) return false;
  TestEqual(TEXT("accent champagne"), Kit->Accent.ToFColorSRGB().ToHex(), FColor::FromHex(TEXT("f2d39b")).ToHex());
  TestEqual(TEXT("the gathering light sits on the Applicator's tip"), Kit->PrepSocket, FName(TEXT("socket_applicator_tip")));
  TestEqual(TEXT("she replaces nothing of the shared effects"), Kit->Replaces.Num(), 0);
  TestEqual(TEXT("the banner's tag"), Kit->CutIn.Tag, FString(TEXT("LUX // LIVE")));
  if (TestTrue(TEXT("the kit paces her Uplink's motes"), static_cast<bool>(Kit->MoteInterval))) {
    TestEqual(TEXT("motes below half progress"), Kit->MoteInterval(0.2f, 0.f), 0.11f);
    TestEqual(TEXT("motes from half progress on"), Kit->MoteInterval(0.5f, 0.f), 0.07f);
    TestEqual(TEXT("motes in the last moments"), Kit->MoteInterval(0.9f, 0.1f), 0.03f);
  }

  // The beats.
  for (const TCHAR* Beat : Beats) {
    const FCyberlaneAbilityEntry* Entry = CyberlaneAbilityRegistry().Find(FName(*(FString(TEXT("lux.")) + Beat)));
    if (!TestNotNull(*FString::Printf(TEXT("lux.%s is registered"), Beat), Entry)) continue;
    TestEqual(*FString::Printf(TEXT("lux.%s belongs to the kit lux"), Beat), Entry->Kit, Lux);
    TestTrue(*FString::Printf(TEXT("lux.%s has a function"), Beat), Entry->Play != nullptr);
  }
  for (const TCHAR* Beat : NotAnswered) {
    TestNull(*FString::Printf(TEXT("lux.%s is not answered"), Beat), CyberlaneAbilityRegistry().Find(FName(*(FString(TEXT("lux.")) + Beat))));
  }
  const FCyberlaneAbilityEntry* Arrive = CyberlaneAbilityRegistry().Find(TEXT("lux.uplinkArrive"));
  const FCyberlaneAbilityEntry* Respawn = CyberlaneAbilityRegistry().Find(TEXT("lux.respawn"));
  TestTrue(TEXT("her re-entry is a recipe of its own (the arrival and her ring light)"), Arrive && Respawn && Arrive->Play != Respawn->Play);

  // The pools: registered with the sheet's counts and orders, each with a shape that has triangles.
  for (const FPoolRow& Row : Pools) {
    const FCyberlaneFxPoolEntry* Pool = CyberlaneFxPoolRegistry().Find(Row.Id);
    if (!TestNotNull(*FString::Printf(TEXT("%s is registered"), Row.Id), Pool)) continue;
    TestEqual(*FString::Printf(TEXT("%s: count"), Row.Id), Pool->Count, Row.Count);
    TestEqual(*FString::Printf(TEXT("%s: draw order"), Row.Id), Pool->Order, Row.Order);
    TestEqual(*FString::Printf(TEXT("%s: ground fade"), Row.Id), Pool->bGroundFade, Row.bGroundFade);
    TestTrue(*FString::Printf(TEXT("%s: its shader file is hers"), Row.Id), Pool->Shader.StartsWith(TEXT("Lux/")));
    FCyberlaneFxShape Shape;
    if (TestTrue(*FString::Printf(TEXT("%s: has a shape"), Row.Id), static_cast<bool>(Pool->Shape))) Pool->Shape(Shape);
    TestTrue(*FString::Printf(TEXT("%s: the shape has triangles and a UV per vertex"), Row.Id),
             Shape.Triangles.Num() >= 3 && Shape.Triangles.Num() % 3 == 0 && Shape.UVs.Num() == Shape.Positions.Num());
  }

  // The helper: the sheet's axes, scales and looks.
  using namespace LuxDraw;
  const FCyberlaneLuxAim East = CyberlaneLuxAimOf(FVector(250.0, 0.0, 40.0));
  TestTrue(TEXT("u is the aim's unit vector on the ground"), East.U.Equals(FVector2D(1.0, 0.0)));
  TestTrue(TEXT("n is (u.y, -u.x)"), East.N.Equals(FVector2D(0.0, -1.0)));
  TestEqual(TEXT("psi = atan2(u.x, u.y)"), East.Yaw, UE_HALF_PI, 1e-6f);
  TestTrue(TEXT("dir(psi) is u"), Dir(East.Yaw).Equals(East.U, 1e-6));
  TestTrue(TEXT("a sheet's scale (x, y up, z forward) in metres is (x, z, y) in centimetres"), Size(1.0, 2.0, 3.0).Equals(FVector(100.0, 300.0, 200.0)));
  TestTrue(TEXT("a height above the road"), AtHeight(FVector(10.0, 20.0, 999.0), 1.3).Equals(FVector(10.0, 20.0, 130.0)));
  TestEqual(TEXT("a beat's centimetres are the sheet's metres"), Metres(450.0), 4.5);

  const FLinearColor Team(0.1f, 0.2f, 0.3f);
  const FCyberlaneFxMesh Plain = Piece(Pool::Beams, Team, 0.2f, FVector::ZeroVector, Size(0.3, 0.3, 1.0));
  TestTrue(TEXT("a piece has the sheet's defaults"), Plain.Ease == 2.2f && Plain.Intensity == 1.8f && Plain.Mode == 0.f && Plain.P1 == 0.f && Plain.Team == Team && Plain.Accent == Champagne());
  TestTrue(TEXT("a beam's half width is its side and its height, its forward one metre per metre of length"), Plain.Scale0.Equals(FVector(30.0, 100.0, 30.0)));
  // A piece of lux:ground carries its look in P1: the run time puts the ground fade where Mode is.
  const FCyberlaneFxMesh Runway = OnRoad(Road::Runway, Team, 0.65f, FVector(100.0, 200.0, 7.0), Size(0.72, 1.0, 2.34), 1.3f);
  TestTrue(TEXT("the ground's look travels in P1"), Runway.P1 == Road::Runway && Runway.Mode == 0.f && Runway.Pool == Pool::Ground);
  TestTrue(TEXT("the ground lies 9 cm above the road"), Runway.At.Equals(FVector(100.0, 200.0, 9.0)));
  // A glyph: evenly scaled and turned to the camera; on the road it lies flat at its height.
  const FCyberlaneFxMesh Frame = Card(Glyph::Brackets, Team, 0.4f, FVector::ZeroVector, 1.7, 1.0);
  TestTrue(TEXT("a card scales evenly and faces the camera"), Frame.bBillboard && Frame.Mode == Glyph::Brackets && Frame.Scale0.Equals(FVector(170.0)) && Frame.Scale1.IsSet() && Frame.Scale1->Equals(FVector(100.0)));
  const FCyberlaneFxMesh Circle = RoadGlyph(Glyph::Ring, Team, 0.9f, FVector(0.0, 0.0, 50.0), 0.1, 0.5, 3.3);
  TestTrue(TEXT("a road glyph lies at its height and grows on the road only"), !Circle.bBillboard && Circle.At.Equals(FVector(0.0, 0.0, 10.0)) && Circle.Scale0.Equals(FVector(50.0, 50.0, 100.0)) && Circle.Scale1.IsSet() && Circle.Scale1->Equals(FVector(330.0, 330.0, 100.0)));
  // A trail: half width in centimetres, the accent champagne.
  const FCyberlaneFxTrail Stroke = Trail(Ribbon::Light, 0.3, 0.22f, 0.3f, 0.5f, Pearl(), 1.f);
  TestTrue(TEXT("a trail's half width is centimetres"), Stroke.HalfWidth == 30.f && Stroke.Mode == Ribbon::Light && Stroke.Record == 0.22f && Stroke.Accent == Champagne());
  return true;
}

#endif
