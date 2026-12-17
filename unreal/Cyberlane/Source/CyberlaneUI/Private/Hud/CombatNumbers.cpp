// The numbers that rise from a unit when it is hit, healed or shielded. Design: docs/unreal/modules/ui/hud.md,
// section CombatNumbers.cpp. Browser reference: game/combatNumbersView.ts, game/combatNumberLayout.ts,
// game/combatFeedback.css. Which numbers exist, their texts and their lives are the view's (Hud::numbers); this file
// places them on the screen against plates, units, structures and panels, and draws them.
#include "CombatNumbers.h"

#include "BarMetrics.h"
#include "HudElement.h"
#include "PlateLayout.h"
#include "TransientLayout.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#endif

namespace CombatNumbers {

using namespace CyberlaneHudPaint;
using cl::view::NumberKind;
using cl::view::NumberRank;

// combatFeedback.css, plain px.
constexpr float BaseSize = 14.f, PersonalSize = 20.f, HeavySize = 24.f;
constexpr int32 Weight = 800;
/** The stroke lies half outside the glyphs: 3 px (4 px for a danger number). */
constexpr float BaseEdge = 1.5f, DangerEdge = 2.f;
constexpr float DropY = 2.f;
/** The outline and shadow colours have no token of the style (hud.md gives them as values of this element). */
const FLinearColor BaseOutline = FCyberlaneUiStyle::Hex(TEXT("#10121c"));
const FLinearColor DangerOutline = FCyberlaneUiStyle::Hex(TEXT("#0a0c14"));
const FLinearColor DropShade = FCyberlaneUiStyle::Hex(TEXT("#080b13"));
// combatNumberLayout.ts and combatNumbersView.ts.
constexpr float RiseReach = 18.f;
constexpr double RiseSeconds = 0.8;
constexpr float Reaches[] = {0.f, 14.f, 34.f, 60.f};
constexpr float Rows[] = {-52.f, -78.f, -104.f, -26.f, 0.f};
constexpr float ViewportInset = 2.f;
constexpr float PanelGap = 2.f;
constexpr float LeastHalf = 18.f, CharWidth = 8.f, HeavyCharWidth = 9.f, HalfPad = 7.f;
constexpr float FallbackSide = 18.f, FallbackRow = -52.f, FallbackStep = 26.f;
constexpr float EdgeY = 14.f;
constexpr double FadeSeconds = 0.15, DangerFadeSeconds = 0.065;
// The boxes of units and structures a number keeps clear of.
constexpr float UnitEdge = 0.62f, UnitPad = 4.f, OperativeHalf = 56.f, OperativeTop = 38.f, UnitTop = 6.f, FeetPad = 8.f;
constexpr float DownHead = 2.6f, CoreHead = 7.5f, StructureHead = 6.6f, StructurePad = 8.f, StructureTop = 10.f, StructureFoot = 7.f;
// The order among numbers ("rank value").
constexpr int32 ObservedValue = 2, PersonalValue = 12, HeavyValue = 3;
/** Among the world marks (layer 0 to 9): over name tags and objective labels. */
constexpr int32 Layer = 4;

bool IsCredit(NumberKind Kind) {
  return Kind == NumberKind::Credits || Kind == NumberKind::LastHit || Kind == NumberKind::Denied;
}

int32 RankValue(const cl::view::CombatNumber& Number) {
  int32 ByKind = 0;
  switch (Number.kind) {
    case NumberKind::Basic: ByKind = 1; break;
    case NumberKind::Heal:
    case NumberKind::Shield: ByKind = 2; break;
    case NumberKind::Program: ByKind = 3; break;
    case NumberKind::Crit: ByKind = 4; break;
    default: break;
  }
  return (Number.rank == NumberRank::Observed ? ObservedValue : PersonalValue) + (Number.heavy ? HeavyValue : 0) + ByKind;
}

struct FNumber {
  FCyberlaneHudText Text;
  /** Remembered from the frame the number was placed in: its offset from its anchor's screen point, and the anchor's height. */
  FVector2D Offset = FVector2D::ZeroVector;
  float AnchorHeight = 0.f;
  bool bPlaced = false;
  // This frame's.
  FVector2D At = FVector2D::ZeroVector;
  float Opacity = 1.f;
  NumberKind Kind = NumberKind::Basic;
  NumberRank Rank = NumberRank::Observed;
  bool bHeavy = false;
  bool bDrawn = false;
  bool bSeen = false;
};

struct FOrdered {
  int32 Value;
  uint32 Serial;
  const cl::view::CombatNumber* Number;
};

class SElement final : public SCyberlaneHudElement {
public:
  virtual void Take(const FCyberlaneUiContext& InContext) override {
    using namespace CyberlaneCombatNumbers;
    const cl::view::Frame& Frame = *InContext.Frame;
    TakeViewport(InContext);
    const float W = static_cast<float>(InContext.Viewport.X), H = static_cast<float>(InContext.Viewport.Y);
    FCyberlanePlateLayout& Plates = FCyberlanePlateLayout::Of(InContext);

    Order.Reset();
    for (const cl::view::CombatNumber& Number : Frame.hud.numbers)
      if (!IsCredit(Number.kind) && Number.rank != NumberRank::Ambient) Order.Add({RankValue(Number), Number.serial, &Number});
    for (auto& Entry : Numbers) Entry.Value.bSeen = Entry.Value.bDrawn = false;
    Personal.Reset();
    if (Order.IsEmpty()) {
      // Nothing lives (or the setting is off and the view lists none): every remembered offset goes.
      Numbers.Reset();
      Plates.SetPersonalBoxes(Personal);
      return;
    }
    Order.Sort([](const FOrdered& A, const FOrdered& B) { return A.Value != B.Value ? A.Value > B.Value : A.Serial < B.Serial; });

    // 1. The obstacles: the plates' list, then every unit with a bar and every visible structure.
    Obstacles.Reset();
    Obstacles.Append(Plates.Obstacles().GetData(), Plates.Obstacles().Num());
    for (const cl::view::Entity& Entity : Frame.entities) {
      const CyberlaneHudBars::FSize Bar = CyberlaneHudBars::Of(Frame, Entity, Entity.id == Frame.self.entity);
      FVector2D P, Edge, Feet;
      if (!Bar.bShown || !InContext.ScreenOf(Entity.pos.x, Bar.Height, Entity.pos.y, P)) continue;
      Edge = Feet = P;
      InContext.ScreenOf(Entity.pos.x + UnitEdge * Bar.Width, Bar.Height, Entity.pos.y, Edge);
      InContext.ScreenOf(Entity.pos.x, 0.0, Entity.pos.y, Feet);
      const bool bOperative = Entity.kind == cl::view::EntityKind::Operative;
      const float Half = FMath::Max(static_cast<float>(Edge.X - P.X) + UnitPad, bOperative ? OperativeHalf : 0.f);
      Obstacles.Emplace(P.X - Half, P.Y - (bOperative ? OperativeTop : UnitTop), P.X + Half, Feet.Y + FeetPad);
    }
    for (const cl::view::Structure& Structure : Frame.structures) {
      if (!Structure.visible) continue;
      const float HeadHeight = Structure.status != cl::view::StructureStatus::Up ? DownHead : Structure.kind == "core" ? CoreHead : StructureHead;
      FVector2D Head, Foot;
      const bool bHead = InContext.ScreenOf(Structure.pos.x, HeadHeight, Structure.pos.y, Head);
      const bool bFoot = InContext.ScreenOf(Structure.pos.x + Structure.radius, 0.0, Structure.pos.y + Structure.radius, Foot);
      // Both points are needed for the box; the browser's projection gave both whenever one was visible.
      if (!bHead || !bFoot) continue;
      const float Half = FMath::Abs(Foot.X - Head.X) + StructurePad;
      Obstacles.Emplace(Head.X - Half, Head.Y - StructureTop, Head.X + Half, Foot.Y + StructureFoot);
    }
    const TArray<FSlateRect> Panels = FCyberlaneTransientLayout::Of(InContext).FixedBounds();
    bool bReduced = false;
    for (const cl::view::Setting& Setting : Frame.settings.settings)
      if (Setting.id == "reducedMotion") bReduced = Setting.on;

    // 3. Each number, the strongest first.
    for (const FOrdered& Entry : Order) {
      const cl::view::CombatNumber& Number = *Entry.Number;
      FNumber& Kept = Numbers.FindOrAdd(Number.serial);
      Kept.bSeen = true;
      Kept.Text.Set(Number.text);
      Kept.Kind = Number.kind;
      Kept.Rank = Number.rank;
      Kept.bHeavy = Number.heavy;
      const bool bOwnFight = Number.rank == NumberRank::Personal || Number.rank == NumberRank::Danger;
      const cl::view::Entity* Target = Frame.find(Number.target);
      if (!Kept.bPlaced) {
        const CyberlaneHudBars::FSize Bar = Target ? CyberlaneHudBars::Of(Frame, *Target, Target->id == Frame.self.entity) : CyberlaneHudBars::FSize();
        Kept.AnchorHeight = Bar.bShown ? FMath::Max(Number.height, Bar.Height) : Number.height;
      }
      const cl::view::Vec2 Where = Target ? Target->pos : Number.pos;
      FVector2D P;
      if (!InContext.ScreenOf(Where.x, Kept.AnchorHeight, Where.y, P)) continue;
      const float Half = FMath::Max(LeastHalf, (*Kept.Text).Len() * (Number.heavy ? HeavyCharWidth : CharWidth) + HalfPad);
      if (!Kept.bPlaced) {
        const int32 Side = Number.slot % 2 != 0 ? -1 : 1;
        FVector2D Place;
        const bool bFound = PlaceNumber(P.X, P.Y, Side, Half, Obstacles, W, H, Place);
        // An observed number without a place is tried again next frame.
        if (!bFound && !bOwnFight) continue;
        Kept.Offset = bFound ? Place - P : FVector2D(Side * (Half + FallbackSide), FallbackRow - FallbackStep * (Number.slot / 2));
        Kept.bPlaced = true;
      }
      const float X = FMath::Clamp(static_cast<float>(P.X + Kept.Offset.X), Half, FMath::Max(Half, W - Half));
      const float Risen = bReduced ? 0.f : Rise(Frame.now - Number.since);
      float Y = FMath::Clamp(static_cast<float>(P.Y + Kept.Offset.Y) - Risen, EdgeY, FMath::Max(EdgeY, H - EdgeY));
      Y = ClearOfPanels(X, Y, Half, HalfHeight, Panels, H);
      const FSlateRect NumberBox(X - Half, Y - HalfHeight, X + Half, Y + HalfHeight);
      if (Number.rank == NumberRank::Observed && !FCyberlaneTransientLayout::ClearOf(NumberBox, Obstacles)) continue;
      Obstacles.Add(NumberBox);
      if (bOwnFight) Personal.Add(NumberBox);
      Kept.At = FVector2D(X, Y);
      Kept.Opacity = static_cast<float>(FMath::Clamp((Number.until - Frame.now) / (Number.rank == NumberRank::Danger ? DangerFadeSeconds : FadeSeconds), 0.0, 1.0));
      Kept.bDrawn = true;
    }
    for (auto It = Numbers.CreateIterator(); It; ++It)
      if (!It.Value().bSeen) It.RemoveCurrent();
    Plates.SetPersonalBoxes(Personal);
  }

private:
  virtual void Draw(const FSurface& Canvas) const override {
    const FCyberlaneUiStyle& Style = Canvas.Style();
    for (const auto& Entry : Numbers) {
      const FNumber& Number = Entry.Value;
      if (!Number.bDrawn) continue;
      const bool bObserved = Number.Rank == NumberRank::Observed;
      const bool bDanger = Number.Rank == NumberRank::Danger;
      const float Size = bObserved ? BaseSize : Number.bHeavy || Number.Kind == NumberKind::Crit ? HeavySize : PersonalSize;
      FInk Ink(Style.Text(Size, Weight), bObserved ? Style.CInk2 : Number.Kind == NumberKind::Heal ? Style.COk : Number.Kind == NumberKind::Shield ? Style.CTech
                                                                                                    : bDanger                          ? Style.CBad
                                                                                                                                       : Style.CInk);
      Ink.Edge = bDanger ? DangerEdge : BaseEdge;
      Ink.EdgeColour = bDanger ? DangerOutline : BaseOutline;
      Ink.Drop = FVector2D(0.0, DropY);
      Ink.DropColour = DropShade;
      const FSurface Faded{Canvas.Out, Canvas.Layer, Canvas.Geometry, Canvas.Context, Canvas.Opacity * Number.Opacity};
      Text(Faded, Number.At, *Number.Text, Ink, EAlign::Centre, EAlign::Centre);
    }
  }

  TMap<uint32, FNumber> Numbers;
  // Kept between frames for their storage only.
  TArray<FOrdered> Order;
  TArray<FSlateRect> Obstacles, Personal;
};

}  // namespace CombatNumbers

bool CyberlaneCombatNumbers::PlaceNumber(float X, float Y, int32 Side, float Half, TConstArrayView<FSlateRect> Obstacles, float W, float H,
                                         FVector2D& OutCentre) {
  using namespace CombatNumbers;
  for (float Reach : Reaches) {
    for (float Row : Rows) {
      for (int32 Sign : {Side, -Side}) {
        const float Cx = Reach == 0.f ? X : X + Sign * (Half + Reach);
        const float Cy = Y + Row;
        const FSlateRect NumberBox(Cx - Half, Cy - HalfHeight, Cx + Half, Cy + HalfHeight);
        const bool bInside = NumberBox.Left >= ViewportInset && NumberBox.Right <= W - ViewportInset && NumberBox.Top >= ViewportInset &&
                             NumberBox.Bottom <= H - ViewportInset;
        // The place must stay clear for the whole rise.
        if (bInside && FCyberlaneTransientLayout::ClearOf(FSlateRect(NumberBox.Left, NumberBox.Top - RiseReach, NumberBox.Right, NumberBox.Bottom), Obstacles)) {
          OutCentre = FVector2D(Cx, Cy);
          return true;
        }
        // At the target's own column there is one place per row, not two.
        if (Reach == 0.f) break;
      }
    }
  }
  return false;
}

float CyberlaneCombatNumbers::ClearOfPanels(float X, float Y, float Half, float HalfBoxHeight, TConstArrayView<FSlateRect> Panels, float H) {
  for (const FSlateRect& Panel : Panels) {
    if (X + Half <= Panel.Left || X - Half >= Panel.Right || Y + HalfBoxHeight <= Panel.Top || Y - HalfBoxHeight >= Panel.Bottom) continue;
    Y = (Panel.Top + Panel.Bottom) * 0.5f < H * 0.5f ? Panel.Bottom + HalfBoxHeight + CombatNumbers::PanelGap : Panel.Top - HalfBoxHeight - CombatNumbers::PanelGap;
  }
  return Y;
}

float CyberlaneCombatNumbers::Rise(double AgeSeconds) {
  const double Progress = FMath::Clamp(AgeSeconds / CombatNumbers::RiseSeconds, 0.0, 1.0);
  return static_cast<float>(CombatNumbers::RiseReach * (1.0 - FMath::Square(1.0 - Progress)));
}

CYBERLANE_REGISTER(Screen, CombatNumbers) {
  Registry.Add(TEXT("CombatNumbers"), CyberlaneHud::Entry<CombatNumbers::SElement>(CombatNumbers::Layer, &CyberlaneHud::InMatch));
}

#if WITH_DEV_AUTOMATION_TESTS
// The browser's cases: packages/client/test/combatReadability.test.ts and hitFeedback.test.ts (combatNumberLayout).
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCyberlaneCombatNumbersTest, "Cyberlane.UI.CombatNumbers", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FCyberlaneCombatNumbersTest::RunTest(const FString&) {
  using namespace CyberlaneCombatNumbers;
  auto BoxAround = [](FVector2D Centre, float Half) { return FSlateRect(Centre.X - Half, Centre.Y - HalfHeight, Centre.X + Half, Centre.Y + HalfHeight); };
  {  // "damage numbers place above the target's bar and stay centred over crowded targets"
    const FSlateRect Body(444, 262, 556, 380);
    TArray<FSlateRect> Obstacles{Body};
    FVector2D First, Second, OverCrowd;
    TestTrue(TEXT("The first number has a place"), PlaceNumber(500, 300, 1, 24, Obstacles, 1920, 1080, First));
    TestTrue(TEXT("The first number sits strictly above the bar"), BoxAround(First, 24).Bottom <= Body.Top);
    Obstacles.Add(BoxAround(First, 24));
    TestTrue(TEXT("The second number has a place"), PlaceNumber(500, 300, -1, 32, Obstacles, 1920, 1080, Second));
    TestTrue(TEXT("A stacked heavy number stays above the bar"), BoxAround(Second, 32).Bottom <= Body.Top);
    TestTrue(TEXT("The second number stacks instead of drifting sideways"), FMath::Abs(Second.X - 500) <= 50);
    const FSlateRect UpperBar(444, 224, 556, 260);
    const TArray<FSlateRect> Crowd{Body, UpperBar};
    TestTrue(TEXT("A crowded number has a place"), PlaceNumber(500, 300, -1, 34, Crowd, 1920, 1080, OverCrowd));
    TestEqual(TEXT("A crowded number stays over the target's centre"), OverCrowd.X, 500.0);
    TestTrue(TEXT("A crowded number rises above the upper bar"), BoxAround(OverCrowd, 34).Bottom <= UpperBar.Top);
  }
  {  // "a damage number never lies over a fixed HUD panel"
    const TArray<FSlateRect> Panels{FSlateRect(512, 0, 1088, 106), FSlateRect(424, 780, 1176, 900)};
    TestEqual(TEXT("Below the scoreboard"), ClearOfPanels(800, 96, 24, 13, Panels, 900), 121.f);
    TestEqual(TEXT("Above the action bar"), ClearOfPanels(800, 790, 24, 13, Panels, 900), 765.f);
    TestEqual(TEXT("Beside a panel it stays where it is"), ClearOfPanels(300, 96, 24, 13, Panels, 900), 96.f);
  }
  {  // "a receipt clears a nearby plate and keeps its text inside the viewport"
    const FSlateRect Plate(85 - 28, 60 - 12, 85 + 28, 60 + 12);
    const TArray<FSlateRect> Obstacles{Plate};
    FVector2D Point;
    if (TestTrue(TEXT("The receipt has a place"), PlaceNumber(44, 60, 1, 18, Obstacles, 1600, 900, Point))) {
      const FSlateRect Placed = BoxAround(Point, 18);
      TestTrue(TEXT("The receipt clears the plate"), Placed.Bottom <= Plate.Top || Placed.Top >= Plate.Bottom || Placed.Right <= Plate.Left);
      TestTrue(TEXT("The receipt stays inside the viewport"), Placed.Left >= 0);
    }
  }
  // "receipts drift from the first frame": the rise is 0 at birth, whole after 800 ms, and eases out between.
  TestEqual(TEXT("No rise at birth"), Rise(0.0), 0.f);
  TestEqual(TEXT("The whole rise after 800 ms"), Rise(0.8), 18.f);
  TestEqual(TEXT("Three quarters of the rise at half the time"), Rise(0.4), 13.5f);
  return true;
}
#endif
