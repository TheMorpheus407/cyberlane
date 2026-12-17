// The Credits a kill, a last hit or an objective pays, rising from the place it happened, and the same as a chip
// beside the Credits of the own panel when that place is off the screen. Design: docs/unreal/modules/ui/hud.md,
// section CreditFloats.cpp. Browser reference: game/effects.ts:229-247, game/world.css:26-45, game/vfxLastHit.css.
#include "CombatNumbers.h"
#include "HudElement.h"
#include "PlateLayout.h"
#include "TransientLayout.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#endif

namespace CreditFloats {

using namespace CyberlaneHudPaint;
using cl::view::NumberKind;

// world.css:26-41, in units of ws.
constexpr float GoldSize = 19.f, GreySize = 11.f;
constexpr float GoldTracking = 0.01f, GreyTracking = 0.14f;
constexpr int32 Weight = 800;
/** The outline lies half outside the glyphs: 3.5 ws px. */
constexpr float Edge = 1.75f;
const FLinearColor Outline = FCyberlaneUiStyle::Hex(TEXT("#070a14"));
/** Metres a text rises over its life. */
constexpr float GoldRise = 1.4f, GreyRise = 1.f;
// effects.ts:229-247: the pop at the start and the fade at the end, over t = age / life.
constexpr float PopShare = 0.15f, PopGain = 0.25f * 6.f;
constexpr float FadeRate = 2.5f;
/** The pop's sizes are drawn in steps of this share, so that a text is shaped a few times, not once per frame. */
constexpr float SizeStep = 0.025f;
/** A gold text's box against the viewer's own combat numbers, px. */
constexpr float GoldHalf = 40.f, GoldHalfHeight = 12.f;
// vfxLastHit.css: the chip beside the own panel's Credits.
constexpr double ChipHold = 0.65, ChipFade = 0.2;
constexpr float ChipSize = 14.f;      // HUD units
constexpr float ChipPadX = 8.f, ChipPadY = 4.f, ChipGap = 4.f, ChipAway = 8.f;  // px
/** The Credits block of the own panel: its right end and its middle, from the panel's top right corner (OperativePanel: head padding 2 u, head height 17 u). */
constexpr float CreditsInset = 2.f, CreditsHead = 17.f;
/** World marks (layer 0 to 9): over combat numbers (4). Off-screen chips sit above OperativePanel (10). */
constexpr int32 WorldLayer = 5;
constexpr int32 ChipLayer = 11;

bool IsCreditKind(NumberKind Kind) {
  return Kind == NumberKind::Credits || Kind == NumberKind::LastHit || Kind == NumberKind::Denied;
}

bool IsOnScreen(const FCyberlaneUiContext& Context, double MapX, double Height, double MapY, float W, float H, FVector2D& OutScreen) {
  return Context.ScreenOf(MapX, Height, MapY, OutScreen) && OutScreen.X >= 0.0 && OutScreen.X < W && OutScreen.Y >= 0.0 && OutScreen.Y < H;
}

struct FFloat {
  uint32 Serial = 0;
  FCyberlaneHudText Text;
  NumberKind Kind = NumberKind::Credits;
  FVector2D At = FVector2D::ZeroVector;
  double Born = 0.0;
  float Scale = 1.f;
  float Opacity = 1.f;
  /** Decided once on the first frame the float is seen (vfxLastHitModel.ts:12-14). */
  bool bDecided = false;
  /** Shown as a chip beside the Credits instead of on the field (its place was off the screen at birth). */
  bool bChip = false;
  bool bDrawn = false;
  bool bSeen = false;
};

/** World-anchored credit and last-hit texts rising over units, structures and objectives (Layer 5). */
class SWorldElement final : public SCyberlaneHudElement {
public:
  virtual void Take(const FCyberlaneUiContext& InContext) override {
    const cl::view::Frame& Frame = *InContext.Frame;
    TakeViewport(InContext);
    const float W = static_cast<float>(InContext.Viewport.X), H = static_cast<float>(InContext.Viewport.Y);
    const TConstArrayView<FSlateRect> Personal = FCyberlanePlateLayout::Of(InContext).Personal();
    for (auto& Entry : Floats) Entry.Value.bSeen = Entry.Value.bDrawn = false;
    for (const cl::view::CombatNumber& Number : Frame.hud.numbers) {
      if (!IsCreditKind(Number.kind)) continue;
      const bool bGold = Number.kind == NumberKind::Credits;
      FFloat& Float = Floats.FindOrAdd(Number.serial);
      Float.Serial = Number.serial;
      Float.bSeen = true;
      Float.Kind = Number.kind;
      Float.Text.Set(Number.text, !bGold);
      const double Life = Number.until - Number.since;
      const double RawAge = Frame.now - Number.since;
      if (Life <= 0.0 || RawAge < -1e-3 || RawAge > Life) continue;
      const double Age = FMath::Max(0.0, RawAge);
      if (!Float.bDecided) {
        FVector2D Birth;
        Float.bChip = bGold && !IsOnScreen(InContext, Number.pos.x, Number.height, Number.pos.y, W, H, Birth);
        Float.Born = Number.since;
        Float.bDecided = true;
      }
      if (Float.bChip) continue;
      const float T = static_cast<float>(Age / Life);
      FVector2D P;
      if (!IsOnScreen(InContext, Number.pos.x, Number.height + (bGold ? GoldRise : GreyRise) * T, Number.pos.y, W, H, P)) continue;
      if (bGold) {
        // A gold text keeps clear of the viewer's own combat numbers when a place is free.
        const FSlateRect Around(P.X - GoldHalf, P.Y - GoldHalfHeight, P.X + GoldHalf, P.Y + GoldHalfHeight);
        FVector2D Place;
        if (!FCyberlaneTransientLayout::ClearOf(Around, Personal) && CyberlaneCombatNumbers::PlaceNumber(P.X, P.Y, -1, GoldHalf, Personal, W, H, Place)) P = Place;
      }
      Float.At = P;
      Float.Scale = 1.f + FMath::RoundToFloat(PopGain * FMath::Max(0.f, PopShare - T) / SizeStep) * SizeStep;
      Float.Opacity = FMath::Min(1.f, FadeRate * (1.f - T));
      Float.bDrawn = true;
    }
    for (auto It = Floats.CreateIterator(); It; ++It)
      if (!It.Value().bSeen) It.RemoveCurrent();
  }

  const TMap<uint32, FFloat>& Entries() const { return Floats; }

private:
  virtual void Draw(const FSurface& Canvas) const override {
    const FCyberlaneUiStyle& Style = Canvas.Style();
    const float Ws = Canvas.Scale().WorldScale;
    for (const auto& Entry : Floats) {
      const FFloat& Float = Entry.Value;
      if (!Float.bDrawn || Float.bChip) continue;
      const bool bGold = Float.Kind == NumberKind::Credits;
      FInk Ink(Style.Text((bGold ? GoldSize : GreySize) * Ws * Float.Scale, Weight, bGold ? GoldTracking : GreyTracking), bGold ? Style.CGold : Style.CInk2);
      Ink.Edge = Edge * Ws;
      Ink.EdgeColour = Outline;
      const FSurface Faded{Canvas.Out, Canvas.Layer, Canvas.Geometry, Canvas.Context, Canvas.Opacity * Float.Opacity};
      Text(Faded, Float.At, *Float.Text, Ink, EAlign::Centre, EAlign::Centre);
    }
  }

  TMap<uint32, FFloat> Floats;
};

/** Off-screen Credit rewards shown as chips beside the own panel's Credits block (Layer 11, over OperativePanel). */
class SChipsElement final : public SCyberlaneHudElement {
public:
  virtual void Take(const FCyberlaneUiContext& InContext) override {
    const cl::view::Frame& Frame = *InContext.Frame;
    TakeViewport(InContext);
    const float W = static_cast<float>(InContext.Viewport.X), H = static_cast<float>(InContext.Viewport.Y);
    for (auto& Entry : Floats) Entry.Value.bSeen = Entry.Value.bDrawn = false;
    Order.Reset();
    for (const cl::view::CombatNumber& Number : Frame.hud.numbers) {
      if (Number.kind != NumberKind::Credits) continue;
      FFloat& Float = Floats.FindOrAdd(Number.serial);
      Float.Serial = Number.serial;
      Float.bSeen = true;
      Float.Kind = Number.kind;
      Float.Text.Set(Number.text, false);
      const double Life = Number.until - Number.since;
      const double RawAge = Frame.now - Number.since;
      if (Life <= 0.0 || RawAge < -1e-3 || RawAge > Life) continue;
      const double Age = FMath::Max(0.0, RawAge);
      if (!Float.bDecided) {
        FVector2D Birth;
        Float.bChip = !IsOnScreen(InContext, Number.pos.x, Number.height, Number.pos.y, W, H, Birth);
        Float.Born = Number.since;
        Float.bDecided = true;
      }
      if (!Float.bChip || Age >= ChipHold + ChipFade) continue;
      Float.Opacity = static_cast<float>(FMath::Clamp(1.0 - (Age - ChipHold) / ChipFade, 0.0, 1.0));
      Float.bDrawn = true;
      Order.Add(Number.serial);
    }
    for (auto It = Floats.CreateIterator(); It; ++It)
      if (!It.Value().bSeen) It.RemoveCurrent();
    Order.Sort([this](uint32 A, uint32 B) {
      const FFloat& FA = Floats[A];
      const FFloat& FB = Floats[B];
      return FA.Born != FB.Born ? FA.Born < FB.Born : A < B;
    });

    bHasPanel = false;
    if (!Order.IsEmpty()) {
      // The own panel is the fixed box at the HUD's left and bottom edge (already reported by OperativePanel at layer 10).
      for (const FSlateRect& Fixed : FCyberlaneTransientLayout::Of(InContext).FixedBounds()) {
        if (FMath::IsNearlyEqual(Fixed.Left, InContext.Scale.Edge, 0.5f) && FMath::IsNearlyEqual(Fixed.Bottom, H - InContext.Scale.Edge, 0.5f)) {
          bHasPanel = true;
          const float U = InContext.Scale.Unit;
          ChipAnchor = FVector2D(Fixed.Right - InContext.Scale.Pad - CreditsInset * U + ChipAway, Fixed.Top + InContext.Scale.Pad + CreditsHead * U * 0.5f);
        }
      }
    }
  }

  const TArray<uint32>& ActiveChips() const { return Order; }
  const TMap<uint32, FFloat>& Entries() const { return Floats; }
  bool HasPanel() const { return bHasPanel; }

private:
  virtual void Draw(const FSurface& Canvas) const override {
    if (Order.IsEmpty() || !bHasPanel) return;
    const FCyberlaneUiStyle& Style = Canvas.Style();
    // A column to the right of the Credits, centred on them, the chips left-aligned.
    const float U = Canvas.Scale().Unit;
    const FSlateFontInfo Font = Style.Mono(ChipSize * U, 750);
    const float Hair = Canvas.Hair();
    const float ChipHeight = ChipSize * U + ChipPadY * 2.f + Hair * 2.f;
    const int32 Chips = Order.Num();
    float Y = ChipAnchor.Y - (Chips * ChipHeight + (Chips - 1) * ChipGap) * 0.5f;
    const int32 Base = Canvas.Layer;
    for (uint32 Serial : Order) {
      const FFloat& Float = Floats[Serial];
      if (!Float.bDrawn || !Float.bChip) continue;
      const FSurface Faded{Canvas.Out, Base, Canvas.Geometry, Canvas.Context, Canvas.Opacity * Float.Opacity};
      const float Width = Measure(Font, *Float.Text, Canvas.PixelScale()).X + ChipPadX * 2.f + Hair * 2.f;
      const FSlateRect Chip(ChipAnchor.X, Y, ChipAnchor.X + Width, Y + ChipHeight);
      Fill(Faded, Chip, Style.HudInset);
      Faded.Lift();
      Border(Faded, Chip, FSides(Style.HudBorder, Style.HudBorder, Style.HudBorder, Style.CGold));
      Faded.Lift();
      TextIn(Faded, Chip, *Float.Text, FInk(Font, Style.CGold), EAlign::Centre, false);
      Y += ChipHeight + ChipGap;
    }
    Canvas.Layer = Base + 2;
  }

  TMap<uint32, FFloat> Floats;
  TArray<uint32> Order;
  FVector2D ChipAnchor = FVector2D::ZeroVector;
  bool bHasPanel = false;
};

}  // namespace CreditFloats

CYBERLANE_REGISTER(Screen, CreditFloats) {
  Registry.Add(TEXT("CreditFloats"), CyberlaneHud::Entry<CreditFloats::SWorldElement>(CreditFloats::WorldLayer, &CyberlaneHud::InMatch));
}

CYBERLANE_REGISTER(Screen, CreditChips) {
  Registry.Add(TEXT("CreditChips"), CyberlaneHud::Entry<CreditFloats::SChipsElement>(CreditFloats::ChipLayer, &CyberlaneHud::InMatch));
}

#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCyberlaneCreditFloatsTest, "Cyberlane.UI.CreditFloats", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FCyberlaneCreditFloatsTest::RunTest(const FString&) {
  using namespace CreditFloats;
  cl::view::Frame Frame;
  Frame.screen = cl::view::Screen::Match;
  Frame.now = 10.0;

  cl::view::CombatNumber Numbers[3];
  // 1: On-screen gold last-hit reward.
  Numbers[0].serial = 1000001;
  Numbers[0].kind = NumberKind::Credits;
  Numbers[0].pos = {50.f, 50.f};
  Numbers[0].height = 1.35f;
  Numbers[0].text = "+24 CR";
  Numbers[0].since = 10.0 + 1e-6;  // slight FP rounding at birth
  Numbers[0].until = 11.1 + 1e-6;
  // 2: Off-screen gold reward (should lock as chip).
  Numbers[1].serial = 1000002;
  Numbers[1].kind = NumberKind::Credits;
  Numbers[1].pos = {-100000.f, -100000.f};
  Numbers[1].height = 1.35f;
  Numbers[1].text = "+30 CR";
  Numbers[1].since = 10.0;
  Numbers[1].until = 11.1;
  // 3: Grey "denied" text on-screen.
  Numbers[2].serial = 1000003;
  Numbers[2].kind = NumberKind::Denied;
  Numbers[2].pos = {52.f, 50.f};
  Numbers[2].height = 1.6f;
  Numbers[2].text = "denied";
  Numbers[2].since = 10.0;
  Numbers[2].until = 10.9;
  Frame.hud.numbers = cl::view::List<cl::view::CombatNumber>(Numbers, 3);

  bool bCameraShowsOrigin = false;
  FCyberlaneUiContext Context = FCyberlaneUiContext::ForPicture(Frame, FVector2D(1920.0, 1280.0));
  Context.Hooks.ScreenOf = [&bCameraShowsOrigin](double MapX, double Height, double MapY, FVector2D& Out) {
    if (MapX < -1000.0 && !bCameraShowsOrigin) return false;
    Out = FVector2D(960.0 + (MapX - 50.0) * 10.0, 640.0 - Height * 20.0);
    return true;
  };
  // Report the OperativePanel's fixed bounds so CreditChips finds its anchor.
  const FSlateRect OwnPanel(Context.Scale.Edge, 1280.0 - Context.Scale.Edge - 180.0, Context.Scale.Edge + 403.2, 1280.0 - Context.Scale.Edge);
  FCyberlaneTransientLayout::Of(Context).ReportFixed(ECyberlaneFixedPanel::OwnPanel, OwnPanel);

  const TSharedRef<SWorldElement> World = SNew(SWorldElement, Context);
  const TSharedRef<SChipsElement> Chips = SNew(SChipsElement, Context);

  // Frame 0 (birth): world gold pops to 1.225, grey is uppercased "DENIED", off-screen is a chip at opacity 1.
  World->Take(Context);
  Chips->Take(Context);
  const FFloat* Gold0 = World->Entries().Find(1000001);
  const FFloat* Denied0 = World->Entries().Find(1000003);
  if (!TestNotNull(TEXT("Gold world float tracked at birth"), Gold0) || !TestNotNull(TEXT("Denied float tracked"), Denied0)) return false;
  const double BirthY = Gold0->At.Y;
  TestTrue(TEXT("Gold world float drawn at birth despite tiny FP rounding"), Gold0->bDrawn && !Gold0->bChip);
  TestEqual(TEXT("Gold pop scale at birth"), Gold0->Scale, 1.225f, 0.001f);
  TestEqual(TEXT("Gold opacity at birth"), Gold0->Opacity, 1.f, 0.001f);
  TestEqual(TEXT("Denied text uppercased"), *Denied0->Text, FString(TEXT("DENIED")));
  TestEqual(TEXT("Exactly one off-screen chip active"), Chips->ActiveChips().Num(), 1);
  TestTrue(TEXT("Chip found OperativePanel"), Chips->HasPanel());
  TestEqual(TEXT("Chip full opacity during hold"), Chips->Entries()[1000002].Opacity, 1.f, 0.001f);

  // Mid-life (t = 0.75 s): even if the camera now sees the off-screen spot, the chip stays a chip and fades (0.5 opacity at 0.75 s).
  Frame.now = 10.75;
  bCameraShowsOrigin = true;
  World->Take(Context);
  Chips->Take(Context);
  const FFloat* GoldMid = World->Entries().Find(1000001);
  TestTrue(TEXT("Gold world float still drawn at 0.75 s"), GoldMid->bDrawn);
  TestEqual(TEXT("Gold world scale settles to 1.0"), GoldMid->Scale, 1.f, 0.001f);
  TestTrue(TEXT("Gold world rises above birth Y"), GoldMid->At.Y < BirthY);
  TestEqual(TEXT("Off-screen reward stays a chip when camera pans"), Chips->ActiveChips().Num(), 1);
  TestEqual(TEXT("Chip fades linearly at 0.75 s (halfway through 200 ms fade)"), Chips->Entries()[1000002].Opacity, 0.5f, 0.02f);

  // After chip expiry (0.88 s): chip is gone, world gold is fading out (T = 0.8 -> opacity 0.5).
  Frame.now = 10.88;
  World->Take(Context);
  Chips->Take(Context);
  TestEqual(TEXT("Off-screen chip expires after 850 ms"), Chips->ActiveChips().Num(), 0);
  TestTrue(TEXT("Gold world float fading at 0.88 s"), World->Entries()[1000001].bDrawn && World->Entries()[1000001].Opacity < 0.6f);
  return true;
}
#endif
