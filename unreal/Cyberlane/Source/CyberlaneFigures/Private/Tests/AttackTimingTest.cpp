// Cyberlane.Figures.AttackTiming: for every figure, ranged and melee, every variant of the chain, the clip the
// director asks for crosses its marker on the first frame at or after the release (Figures.md 4.3, 4.9, 8).
#include "Anim/AttackTiming.h"
#include "Anim/ClipDirector.h"
#include "CyberlaneFigureTable.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace {
const EAutomationTestFlags kFlags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter;
const TCHAR* const kFigures[] = {TEXT("afk"), TEXT("halo"), TEXT("hush"), TEXT("lux"), TEXT("magpie"), TEXT("mvp"), TEXT("oma"), TEXT("opal"), TEXT("sudo"), TEXT("volty")};
// The table of Figures.md 4.9, written here a second time on purpose: fire and hit marker per figure.
const float kMarkers[][2] = {{0.2f, 0.25f}, {0.2f, 0.25f}, {0.2f, 0.25f}, {0.2f, 0.22f}, {0.2f, 0.25f}, {0.2f, 0.25f}, {0.2f, 0.22f}, {0.2f, 0.25f}, {0.2f, 0.2f}, {0.24f, 0.26f}};
}  // namespace

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCyberlaneAttackTimingTest, "Cyberlane.Figures.AttackTiming", kFlags)
bool FCyberlaneAttackTimingTest::RunTest(const FString&) {
  const FCyberlaneFigureTable& Table = FCyberlaneFigureTable::Get();
  if (!TestTrue(TEXT("the figure data is there"), Table.IsLoaded())) return false;
  // Any clip is long enough here; the lengths of the delivered clips are the import's proof.
  const auto Length = [](FName) { return 5.f; };
  const double Step = 1.0 / 60.0;
  int32 Cases = 0;
  for (int32 F = 0; F < UE_ARRAY_COUNT(kFigures); ++F) {
    const FCyberlaneModelInfo* Model = Table.Operative(FName(kFigures[F]));
    if (!TestNotNull(*FString::Printf(TEXT("%s is in the table"), kFigures[F]), Model)) continue;
    for (int32 Melee = 0; Melee < 2; ++Melee) {
      const TCHAR* Base = Melee ? TEXT("attack_melee") : TEXT("attack_ranged");
      int32 Variants = 1;
      while (Model->Clip(FName(*FString::Printf(TEXT("%s_%d"), Base, Variants + 1)))) ++Variants;
      TestTrue(*FString::Printf(TEXT("%s has variants of %s"), kFigures[F], Base), Variants >= 2);
      for (int32 Combo = 0; Combo <= Variants; ++Combo) {
        // Known ahead (the stand-in, the own Operative) and known at its beat (others in a live match).
        for (int32 AtBeat = 0; AtBeat < 2; ++AtBeat) {
          cl::view::Entity Body;
          Body.action.kind = cl::view::ActionKind::Attack;
          Body.action.serial = 7;
          Body.action.releaseAt = 10.0 + 0.0041 * Combo;  // not on a frame's time
          Body.action.startedAt = AtBeat ? Body.action.releaseAt : Body.action.releaseAt - 0.25;
          Body.action.target = 3;
          Body.action.reach = Melee ? 0.8f : 4.f;
          Body.action.combo = Combo;
          const double Strike = Body.action.releaseAt + (AtBeat ? 0.03 : 0.0);
          const FName Wanted = Combo % Variants == 0 ? FName(Base) : FName(*FString::Printf(TEXT("%s_%d"), Base, Combo % Variants + 1));
          const FString What = FString::Printf(TEXT("%s %s combo %d%s"), kFigures[F], Base, Combo, AtBeat ? TEXT(" at its beat") : TEXT(""));
          float Before = -1.f;
          bool bCrossed = false;
          for (double Now = Body.action.startedAt - 2 * Step; Now < Body.action.releaseAt + 0.3; Now += Step) {
            const FCyberlaneClipWish Wish = CyberlaneOperativeClip(*Model, Body, Now, Length);
            if (Now >= Body.action.startedAt && Wish.Clip != Wanted && Wish.Clip != FName("idle")) AddError(What + TEXT(": plays ") + Wish.Clip.ToString());
            if (Wish.Clip != Wanted) continue;
            if (!bCrossed && Wish.Time >= kMarkers[F][Melee] - 1e-4f) {
              bCrossed = true;
              TestTrue(What + TEXT(": the marker is crossed on the first frame at or after the strike"), Now >= Strike - 1e-6 && Now < Strike + Step + 1e-6);
              TestTrue(What + TEXT(": the frame before stood before the marker"), Before < kMarkers[F][Melee]);
            }
            Before = Wish.Time;
          }
          TestTrue(What + TEXT(": the marker is crossed"), bCrossed);
          ++Cases;
        }
      }
    }
  }
  // Without a target the attack is the ranged one; walking cuts the clip 0.11 s after its marker.
  if (const FCyberlaneModelInfo* Model = Table.Operative(FName("halo"))) {
    cl::view::Entity Body;
    Body.action.kind = cl::view::ActionKind::Attack;
    Body.action.releaseAt = 10.0;
    Body.action.startedAt = 9.75;
    Body.action.reach = 0.f;
    TestEqual(TEXT("no target: ranged"), CyberlaneOperativeClip(*Model, Body, 10.0, Length).Clip, FName("attack_ranged"));
    Body.speed = 3.f;
    TestEqual(TEXT("walking, 0.10 s after the marker: still the attack"), CyberlaneOperativeClip(*Model, Body, 10.10, Length).Clip, FName("attack_ranged"));
    TestEqual(TEXT("walking, 0.12 s after the marker: the run"), CyberlaneOperativeClip(*Model, Body, 10.12, Length).Clip, FName("run"));
  }
  AddInfo(FString::Printf(TEXT("%d attacks checked"), Cases));
  return true;
}

#endif
