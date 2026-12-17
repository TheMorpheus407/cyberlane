// The shop's window: overlay, the octagon shell, top bar, hero, footer, the sheet grid with its three panels and the
// inspector, and the switch to the Program editor's views. Also the build-order editor's variant of the window.
// Design: docs/unreal/modules/ui/shop.md, sections ShopWindow.cpp and OrderEditor.cpp (the window's differences).
// Browser reference: packages/client/src/shop/shop.ts, sheetView.ts, presets/editorView.ts, game/input.ts:91-99,
// ui/shop.css, ui/presets.css.
#include "Common/KeyMap.h"
#include "Common/SPortrait.h"
#include "Common/STooltip.h"
#include "CyberlaneScreenRegistry.h"
#include "Engine/Texture2D.h"
#include "Framework/Application/SlateApplication.h"
#include "Inspector.h"
#include "OrderShare.h"
#include "SheetPanel.h"
#include "SheetSplit.h"
#include "ShopViews.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SSpacer.h"
#include "Widgets/Layout/SWidgetSwitcher.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"

namespace ShopWindow {
namespace {
using cl::view::ShopView;

// The shell and its window.
constexpr float MaxWidth = 1590.f, MaxHeight = 908.f, FrameWidth = 2.f;
// The wallet's pill and pulse, on the display clock.
constexpr double DeltaSeconds = 1.5, DeltaFadeSeconds = 0.2;
constexpr float DeltaRise = 4.f;
constexpr double ArtScaleSeconds = 0.22;
// The refund pop.
constexpr double PopSeconds = 0.09;

// The binding of an action in the frame's settings ("shop"): its key code and whether it is bound with Shift.
const cl::view::Setting* Binding(const cl::view::Frame& Frame, cl::view::Text Action) {
  for (const cl::view::Setting& Setting : Frame.settings.settings) {
    if (Setting.id == Action) return &Setting;
  }
  return nullptr;
}

const cl::view::ShopRow* FindRow(cl::view::List<cl::view::ShopRow> Rows, const std::string& Key) {
  for (const cl::view::ShopRow& Row : Rows) {
    if (Row.key == Key) return &Row;
  }
  return nullptr;
}

bool IsInside(const SWidget* Widget, const SWidget& Ancestor) {
  for (; Widget; Widget = Widget->GetParentWidget().Get()) {
    if (Widget == &Ancestor) return true;
  }
  return false;
}

// ---- The overlay: it fills the viewport and takes the pointer, so that nothing under the shop is clicked.
class SBackdrop final : public SLeafWidget {
public:
  SLATE_BEGIN_ARGS(SBackdrop) : _IsVoid(false) {}
  /** The build-order editor stands on an opaque void; the match's shop on a soft dark that leaves the HUD visible. */
  SLATE_ARGUMENT(bool, IsVoid)
  SLATE_END_ARGS()

  void Construct(const FArguments& InArgs) {
    bVoid = InArgs._IsVoid;
    SetCanTick(false);
  }

private:
  virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D::ZeroVector; }
  virtual int32 OnPaint(const FPaintArgs&, const FGeometry& AllottedGeometry, const FSlateRect&, FSlateWindowElementList& OutDrawElements, int32 LayerId,
                        const FWidgetStyle& InWidgetStyle, bool) const override {
    const FShopPalette& P = FShopPalette::Get();
    const ShopPaint::FPaint Paint{OutDrawElements, LayerId, AllottedGeometry, InWidgetStyle.GetColorAndOpacityTint().A};
    if (bVoid) {
      ShopPaint::Box(Paint, ShopPaint::Whole(AllottedGeometry), P.VoidBackdrop);
    } else {
      ShopPaint::Radial(Paint, ShopPaint::Whole(AllottedGeometry), P.BackdropCentre, P.BackdropEdge);
    }
    return LayerId;
  }
  virtual FReply OnMouseButtonDown(const FGeometry&, const FPointerEvent&) override { return FReply::Handled(); }
  virtual FReply OnMouseButtonUp(const FGeometry&, const FPointerEvent&) override { return FReply::Handled(); }
  virtual FReply OnMouseButtonDoubleClick(const FGeometry&, const FPointerEvent&) override { return FReply::Handled(); }
  virtual FReply OnMouseWheel(const FGeometry&, const FPointerEvent&) override { return FReply::Handled(); }

  bool bVoid = false;
};

// ---- The shell: the octagon frame around the window, its glow and shadow.
class SShell final : public SCompoundWidget {
public:
  SLATE_BEGIN_ARGS(SShell) : _Env(nullptr) {}
  SLATE_ARGUMENT(FShopEnv*, Env)
  SLATE_ARGUMENT(FMargin, Padding)
  SLATE_DEFAULT_SLOT(FArguments, Content)
  SLATE_END_ARGS()

  void Construct(const FArguments& InArgs) {
    Env = InArgs._Env;
    ChildSlot.Padding(InArgs._Padding + FMargin(FrameWidth))[InArgs._Content.Widget];
    SetClipping(EWidgetClipping::ClipToBounds);
  }
  /** A file or a text is dragged over the window: the dashed outline shows. */
  void SetIsDropTarget(bool bInTarget) { bDropTarget = bInTarget; }

private:
  virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect, FSlateWindowElementList& OutDrawElements,
                        int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override {
    const FShopPalette& P = FShopPalette::Get();
    const float Opacity = InWidgetStyle.GetColorAndOpacityTint().A;
    const FSlateRect Outer = ShopPaint::Whole(AllottedGeometry);
    const float Cut = Env->Ui->Scale.ShellCut;
    // Inside the 2 px of frame the same octagon: its cut is shorter by the frame's width along both sides of a corner.
    const float InnerCut = Cut - FrameWidth * (2.f - UE_SQRT_2);
    const FSlateRect Inner = Outer.ExtendBy(-FrameWidth);
    const auto OuterShape = ShopPaint::Octagon(Outer, Cut);
    const auto InnerShape = ShopPaint::Octagon(Inner, InnerCut);
    ShopPaint::FPaint Paint{OutDrawElements, LayerId, AllottedGeometry, Opacity};
    ShopPaint::Gradient(Paint, Outer, P.Frame, OuterShape);
    ++Paint.Layer;
    ShopPaint::Gradient(Paint, Inner, P.WindowBg, InnerShape);
    ++Paint.Layer;
    // The diagonals have no antialiasing of their own: a line along each outline gives them a clean edge.
    ShopPaint::Outline(Paint, ShopPaint::Octagon(Outer.ExtendBy(-0.5f), Cut), P.Frame.Stops[1].Colour, 1.f);
    ShopPaint::Outline(Paint, ShopPaint::Octagon(Inner.ExtendBy(-0.5f), InnerCut), P.WindowInnerLine, 1.f);
    if (bDropTarget) {
      // A 2 px dashed accent outline, 4 px inside: two dashed hairlines side by side.
      constexpr float DropInset = 4.f, DashLength = 6.f;
      ShopPaint::Dashed(Paint, Outer.ExtendBy(-DropInset), Env->Style().CAccent, DashLength);
      ShopPaint::Dashed(Paint, Outer.ExtendBy(-DropInset - 1.f), Env->Style().CAccent, DashLength);
    }
    return SCompoundWidget::OnPaint(Args, AllottedGeometry, MyCullingRect, OutDrawElements, Paint.Layer + 1, InWidgetStyle, bParentEnabled);
  }

  FShopEnv* Env = nullptr;
  bool bDropTarget = false;
};

// The shell's glow and drop shadow lie outside its box, which is clipped: a widget of their own under the shell.
class SShellGlow final : public SLeafWidget {
public:
  SLATE_BEGIN_ARGS(SShellGlow) : _Env(nullptr) {}
  SLATE_ARGUMENT(FShopEnv*, Env)
  SLATE_END_ARGS()

  void Construct(const FArguments& InArgs) {
    Env = InArgs._Env;
    SetCanTick(false);
  }

private:
  virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D::ZeroVector; }
  virtual int32 OnPaint(const FPaintArgs&, const FGeometry& AllottedGeometry, const FSlateRect&, FSlateWindowElementList& OutDrawElements, int32 LayerId,
                        const FWidgetStyle& InWidgetStyle, bool) const override {
    const FShopPalette& P = FShopPalette::Get();
    const ShopPaint::FPaint Paint{OutDrawElements, LayerId, AllottedGeometry, InWidgetStyle.GetColorAndOpacityTint().A};
    // The octagon's corners are cut by `Cut`: a corner radius of the same reach follows it closely enough for a blur.
    const float Radius = Env->Ui->Scale.ShellCut * 0.6f;
    ShopPaint::Glow(Paint, ShopPaint::Whole(AllottedGeometry), P.ShellShadow, Radius);
    ShopPaint::Glow(Paint, ShopPaint::Whole(AllottedGeometry), P.ShellGlow, Radius);
    return LayerId;
  }

  FShopEnv* Env = nullptr;
};

// ---- The hero's wallet: the credits box with the pulse of a purchase and the delta pill above it.
class SWallet final : public SCompoundWidget {
public:
  SLATE_BEGIN_ARGS(SWallet) : _Env(nullptr) {}
  SLATE_ARGUMENT(FShopEnv*, Env)
  SLATE_END_ARGS()

  void Construct(const FArguments& InArgs) {
    Env = InArgs._Env;
    const FCyberlaneUiStyle& Style = Env->Style();
    ChildSlot[SAssignNew(Box, SShopBox).Look(LookOf(0)).Padding(FMargin(Env->Vw(10.f, 0.9f, 15.f), Env->Vh(6.f, 0.7f, 10.f)))[
        SNew(SHorizontalBox) +
        SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, Env->Vw(6.f, 0.6f, 10.f), 0.f)[
            SNew(SShopCoin).Size(Env->Vw(22.f, 1.65f, 28.f))] +
        SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)[
            SNew(STextBlock).Text(FText::FromString(TEXT("Credits"))).Font(Style.Text(Env->Vw(12.f, 0.88f, 15.f), 600)).ColorAndOpacity(Style.CInk2)] +
        SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[
            SAssignNew(Credits, SShopLabel).Font(Style.Text(Env->Vw(20.f, 1.75f, 30.f), 800)).ColorAndOpacity(Style.CGold)]]];
  }

  void Update(const cl::view::ShopHero& Hero) {
    Credits->Show(Hero.credits);
    if (Delta.Set(Hero.delta)) DeltaSize = ShopPaint::Measure(Delta.Get().ToString(), Env->Style().Text(11.f, 800));
    bGain = Hero.deltaGain;
    DeltaAt = Hero.deltaAt;
    // For the pill's 1.5 s the box is pulsed in the purchase's or the sale's colour.
    const bool bLive = !Hero.delta.empty() && Env->Now >= DeltaAt && Env->Now < DeltaAt + DeltaSeconds;
    const int32 Pulse = !bLive ? 0 : bGain ? 2 : 1;
    if (Pulse != ShownPulse) {
      ShownPulse = Pulse;
      Box->SetLook(LookOf(Pulse));
    }
  }

private:
  FShopBoxLook LookOf(int32 Pulse) const {
    const FShopPalette& P = FShopPalette::Get();
    const FCyberlaneUiStyle& Style = Env->Style();
    FShopBoxLook Look;
    Look.Fill = P.CreditsFill;
    Look.TopLine = P.CreditsTopLine;
    Look.Border = Pulse == 1 ? Style.CGold : Pulse == 2 ? Style.COk : P.RimHi;
    Look.Shadow = &P.CreditsShadow;
    Look.Glow = Pulse == 1 ? &P.CreditsPulseBuy : Pulse == 2 ? &P.CreditsPulseSell : nullptr;
    Look.Round(4.f);
    return Look;
  }

  virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect, FSlateWindowElementList& OutDrawElements,
                        int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override {
    int32 Top = SCompoundWidget::OnPaint(Args, AllottedGeometry, MyCullingRect, OutDrawElements, LayerId, InWidgetStyle, bParentEnabled);
    // The pill: in over 200 ms while it rises 4 px, out over 200 ms from 1.5 s on. None while there is no delta (the
    // browser drew an empty one).
    const double Since = Env->Now - DeltaAt;
    if (Delta.Get().IsEmpty() || Since < 0. || Since >= DeltaSeconds + DeltaFadeSeconds) return Top;
    const FShopPalette& P = FShopPalette::Get();
    const FCyberlaneUiStyle& Style = Env->Style();
    const float In = static_cast<float>(FMath::Clamp(Since / DeltaFadeSeconds, 0., 1.));
    const float Out = static_cast<float>(FMath::Clamp((Since - DeltaSeconds) / DeltaFadeSeconds, 0., 1.));
    constexpr float PadX = 7.f, PadY = 2.f, RightIn = 12.f, Above = 5.f;
    const FVector2D Size(DeltaSize.X + 2. * PadX, DeltaSize.Y + 2. * PadY);
    const FVector2D At(AllottedGeometry.GetLocalSize().X - RightIn - Size.X, -Above - Size.Y + DeltaRise * (1.f - Style.Ease(In)));
    const FLinearColor& Ink = bGain ? Style.COk : Style.CGold;
    const float Opacity = InWidgetStyle.GetColorAndOpacityTint().A * In * (1.f - Out);
    ShopPaint::Box({OutDrawElements, Top + 1, AllottedGeometry, Opacity}, FSlateRect(At.X, At.Y, At.X + Size.X, At.Y + Size.Y),
                   bGain ? P.DeltaGainFill : P.DeltaSpendFill, Ink, 1.f, 3.f);
    ShopPaint::Text({OutDrawElements, Top + 2, AllottedGeometry, Opacity}, At + FVector2D(PadX, PadY), Delta.Get().ToString(), Style.Text(11.f, 800), Ink);
    return Top + 2;
  }

  FShopEnv* Env = nullptr;
  TSharedPtr<SShopBox> Box;
  TSharedPtr<SShopLabel> Credits;
  CyberlaneUiText::FKept Delta;
  FVector2D DeltaSize = FVector2D::ZeroVector;
  double DeltaAt = 0.;
  bool bGain = false;
  int32 ShownPulse = 0;
};

// ---- The hero column: the figure's stage painting under its name, the chassis badge and the wallet.
class SHero final : public SCompoundWidget {
public:
  SLATE_BEGIN_ARGS(SHero) : _Env(nullptr) {}
  SLATE_ARGUMENT(FShopEnv*, Env)
  SLATE_END_ARGS()

  void Construct(const FArguments& InArgs) {
    Env = InArgs._Env;
    const FShopPalette& P = FShopPalette::Get();
    const FCyberlaneUiStyle& Style = Env->Style();
    constexpr float LabelTracking = 0.24f, NameTracking = -0.04f, NameLineHeight = 0.94f, DisplayLineHeight = 1.21f, BadgeTracking = 0.04f;
    FShopBoxLook Badge;
    Badge.Fill = P.ChassisFill;
    Badge.Border = P.Rim;
    Badge.Shadow = &P.ChassisShadow;
    Badge.Round(3.f);
    const float Side = Env->Vw(11.f, 1.f, 18.f);
    const float Margin = Env->Vh(7.f, 0.8f, 12.f);
    ChildSlot.Padding(1.f)[
        SNew(SOverlay) +
        // The caption, top left.
        SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Top).Padding(Side, Env->Vh(7.f, 0.85f, 13.f), Side, 0.f)[
            SNew(SVerticalBox) +
            SVerticalBox::Slot().AutoHeight()[
                SNew(STextBlock)
                    .Text(FText::FromString(TEXT("Operative")))
                    .Font(Style.Text(Env->Vw(9.5f, 0.72f, 13.f), 750, LabelTracking))
                    .ColorAndOpacity(Style.CAccent)
                    .TransformPolicy(ETextTransformPolicy::ToUpper)
                    .ShadowOffset(FVector2D(P.CaptionShadow.Offset))
                    .ShadowColorAndOpacity(P.CaptionShadow.Colour)] +
            // A line height of 0.94 is less than the face's own: the line keeps its height (a shorter one would cut
            // the letters) and is moved up by half the difference instead.
            SVerticalBox::Slot().AutoHeight().Padding(0.f, -0.5f * (DisplayLineHeight - NameLineHeight) * Env->Vw(36.f, 3.4f, 62.f), 0.f, 0.f)[
                SAssignNew(Name, SShopLabel)
                    .Font(Style.Display(Env->Vw(36.f, 3.4f, 62.f), NameTracking))
                    .ColorAndOpacity(Style.CInk)
                    .TransformPolicy(ETextTransformPolicy::ToUpper)
                    .ShadowOffset(FVector2D(P.CaptionShadow.Offset))
                    .ShadowColorAndOpacity(P.CaptionShadow.Colour)]] +
        // The bottom block: chassis badge over the wallet, gap 5.
        SOverlay::Slot().VAlign(VAlign_Bottom).Padding(Margin)[
            SNew(SVerticalBox) +
            SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Left).Padding(0.f, 0.f, 0.f, 5.f)[
                SAssignNew(ChassisBox, SShopBox).Look(Badge).Padding(FMargin(8.f, 2.f)).Visibility(EVisibility::Collapsed)[
                    SAssignNew(Chassis, SShopLabel).Font(Style.Text(Env->Vw(10.f, 0.72f, 11.5f), 750, BadgeTracking)).ColorAndOpacity(Style.CAccent)]] +
            SVerticalBox::Slot().AutoHeight()[SAssignNew(Wallet, SWallet).Env(Env)]]];
    SetClipping(EWidgetClipping::ClipToBounds);
    SetVisibility(EVisibility::HitTestInvisible);
  }

  void Update(const cl::view::ShopHero& Hero) {
    Name->Show(Hero.name);
    Chassis->Show(Hero.chassis);
    ChassisBox->SetVisibility(Hero.chassis.empty() ? EVisibility::Collapsed : EVisibility::HitTestInvisible);
    Wallet->Update(Hero);
    if (ShownFigure != Hero.figure) {
      ShownFigure.assign(Hero.figure);
      const FString Figure = CyberlaneUiText::String(Hero.figure);
      // The stage painting; a figure without one shows its portrait.
      UTexture2D* Painting = Figure.IsEmpty() ? nullptr : ShopParts::Picture(FString::Printf(TEXT("/Game/UI/Gen/Stages/%s.%s"), *Figure, *Figure));
      Art = FSlateBrush();
      bPainting = Painting != nullptr;
      if (Painting) {
        Art.SetResourceObject(Painting);
        ArtSize = FVector2D(Painting->GetSizeX(), Painting->GetSizeY());
      }
      Portrait = bPainting ? CyberlanePortrait::FArt() : CyberlanePortrait::Find(Hero.figure);
      ArtScale = ArtScaleFrom = ArtScaleTo = Hero.artScale;
    }
    // A change of the chassis' scale runs over 220 ms.
    if (Hero.artScale != ArtScaleTo) {
      ArtScaleFrom = ArtScale;
      ArtScaleTo = Hero.artScale;
      ArtScaleAt = FSlateApplication::Get().GetCurrentTime();
    }
    const float Moved = static_cast<float>(FMath::Clamp((FSlateApplication::Get().GetCurrentTime() - ArtScaleAt) / ArtScaleSeconds, 0., 1.));
    ArtScale = FMath::Lerp(ArtScaleFrom, ArtScaleTo, Env->Style().Ease(Moved));
  }

private:
  virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect, FSlateWindowElementList& OutDrawElements,
                        int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override {
    const FShopPalette& P = FShopPalette::Get();
    const float Opacity = InWidgetStyle.GetColorAndOpacityTint().A;
    const FSlateRect Card = ShopPaint::Whole(AllottedGeometry);
    const FVector2D Size = Card.GetSize();
    constexpr float Radius = 4.f;
    // Shares of the card's height: where the image begins, its faded top, the two shades.
    constexpr float ArtTop = 0.055f, ArtFade = 0.10f, TopShade = 0.16f, BottomShade = 0.20f;
    // The painting's point held at the same point of the area, and the point it scales about.
    const FVector2D Held(0.158, 0.36), Pivot(0.5, 0.18);
    ShopPaint::FPaint Paint{OutDrawElements, LayerId, AllottedGeometry, Opacity};
    ShopPaint::Gradient(Paint, Card, P.HeroBg, Radius);
    ++Paint.Layer;
    const FSlateRect Area(0.f, Size.Y * ArtTop, Size.X, Size.Y);
    const FVector2D AreaSize = Area.GetSize();
    if (bPainting && ArtSize.X > 0. && ArtSize.Y > 0.) {
      // Scaled to cover, then by the chassis about the pivot.
      const double Cover = FMath::Max(AreaSize.X / ArtSize.X, AreaSize.Y / ArtSize.Y);
      const FVector2D Drawn = ArtSize * Cover;
      const FVector2D Covered = FVector2D(Area.GetTopLeft()) + (AreaSize - Drawn) * Held;
      const FVector2D About = FVector2D(Area.GetTopLeft()) + AreaSize * Pivot;
      const FVector2D TopLeft = About + (Covered - About) * ArtScale;
      FSlateDrawElement::MakeBox(OutDrawElements, Paint.Layer,
                                 AllottedGeometry.ToPaintGeometry(FVector2f(Drawn * ArtScale), FSlateLayoutTransform(FVector2f(TopLeft))), &Art,
                                 ESlateDrawEffect::None, FLinearColor(1.f, 1.f, 1.f, Opacity));
    } else if (Portrait.Index != INDEX_NONE) {
      FGeometry PortraitGeometry;
      CyberlanePortrait::Paint(CyberlaneUiBrushes::Inset(Paint, FVector2D(Area.GetTopLeft()), AreaSize, PortraitGeometry), Portrait, false);
    }
    ++Paint.Layer;
    // The image's top tenth comes out of the card's blue; the shades keep caption and wallet readable.
    ShopPaint::Gradient(Paint, FSlateRect(0.f, Area.Top, Size.X, Area.Top + AreaSize.Y * ArtFade), P.HeroArtFade, 0.f);
    ShopPaint::Gradient(Paint, FSlateRect(0.f, 0.f, Size.X, Size.Y * TopShade), P.HeroTopShade, 0.f);
    ShopPaint::Gradient(Paint, FSlateRect(0.f, Size.Y * (1.f - BottomShade), Size.X, Size.Y), P.HeroBottomShade, 0.f);
    const int32 Top = SCompoundWidget::OnPaint(Args, AllottedGeometry, MyCullingRect, OutDrawElements, Paint.Layer + 1, InWidgetStyle, bParentEnabled);
    const ShopPaint::FPaint Rim{OutDrawElements, Top + 1, AllottedGeometry, Opacity};
    ShopPaint::Box(Rim, Card.ExtendBy(-1.f), FLinearColor::Transparent, P.HeroInnerLine, 1.f, Radius - 1.f);
    ShopPaint::Box(Rim, Card, FLinearColor::Transparent, P.RimHi, 1.f, Radius);
    return Top + 1;
  }

  FShopEnv* Env = nullptr;
  TSharedPtr<SShopLabel> Name, Chassis;
  TSharedPtr<SShopBox> ChassisBox;
  TSharedPtr<SWallet> Wallet;
  std::string ShownFigure;
  FSlateBrush Art;
  FVector2D ArtSize = FVector2D::ZeroVector;
  bool bPainting = false;
  CyberlanePortrait::FArt Portrait;
  float ArtScale = 1.f, ArtScaleFrom = 1.f, ArtScaleTo = 1.f;
  double ArtScaleAt = 0.;
};

// ---- What floats over the panels: one button's refund pop or sell-lock box, above every list's clipping.
class SFloatLayer final : public SLeafWidget {
public:
  SLATE_BEGIN_ARGS(SFloatLayer) : _Env(nullptr) {}
  SLATE_ARGUMENT(FShopEnv*, Env)
  SLATE_END_ARGS()

  void Construct(const FArguments& InArgs) {
    Env = InArgs._Env;
    SetCanTick(false);
    SetVisibility(EVisibility::HitTestInvisible);
  }

private:
  virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D::ZeroVector; }
  virtual int32 OnPaint(const FPaintArgs&, const FGeometry& AllottedGeometry, const FSlateRect&, FSlateWindowElementList& OutDrawElements, int32 LayerId,
                        const FWidgetStyle& InWidgetStyle, bool) const override {
    const FShopFloat& Float = Env->Float;
    const TSharedPtr<const SWidget> Anchor = Float.Anchor.Pin();
    if (!Anchor || Float.Text.IsEmpty()) return LayerId;
    const FShopPalette& P = FShopPalette::Get();
    const FCyberlaneUiStyle& Style = Env->Style();
    // The button's box in this layer's units.
    const FGeometry& Button = Anchor->GetCachedGeometry();
    const FVector2D ButtonAt = AllottedGeometry.AbsoluteToLocal(Button.GetAbsolutePosition());
    const FVector2D ButtonSize = AllottedGeometry.AbsoluteToLocal(Button.GetAbsolutePosition() + Button.GetAbsoluteSize()) - ButtonAt;
    const FString Words = Float.Text.ToString();
    const float Opacity = InWidgetStyle.GetColorAndOpacityTint().A;
    if (Float.bLockBox) {
      // The sell lock's box: at once, directly under the button, right edges aligned.
      const FSlateFontInfo Font = Style.Text(Style.TSmall);
      const FVector2D TextSize = ShopPaint::Measure(Words, Font);
      constexpr float PadX = 8.f, PadY = 4.f;
      const FVector2D Size(TextSize.X + 2. * PadX, TextSize.Y + 2. * PadY);
      const FVector2D At(ButtonAt.X + ButtonSize.X - Size.X, ButtonAt.Y + ButtonSize.Y);
      ShopPaint::Box({OutDrawElements, LayerId, AllottedGeometry, Opacity}, FSlateRect(At.X, At.Y, At.X + Size.X, At.Y + Size.Y), Style.CPanel, Style.CLineStrong);
      ShopPaint::Text({OutDrawElements, LayerId + 1, AllottedGeometry, Opacity}, At + FVector2D(PadX, PadY), Words, Font, Style.CInk);
      return LayerId + 1;
    }
    // The refund pop: over 90 ms with 2 px of rise, 6 px from the button, a diamond caret on the edge towards it.
    const float In = Style.Ease(static_cast<float>(FMath::Clamp((FSlateApplication::Get().GetCurrentTime() - Float.Since) / PopSeconds, 0., 1.)));
    const FSlateFontInfo Font = Style.Mono(10.f, 700);
    const FVector2D TextSize = ShopPaint::Measure(Words, Font);
    constexpr float PadX = 7.f, PadY = 2.5f, Away = 6.f, PopRise = 2.f, Caret = 6.f, CaretFromRight = 0.3f, Radius = 3.f;
    const FVector2D Size(TextSize.X + 2. * PadX, TextSize.Y + 2. * PadY);
    const double Travel = PopRise * (1.f - In);
    const FVector2D At(ButtonAt.X + ButtonSize.X - Size.X, Float.bAbove ? ButtonAt.Y - Away - Size.Y - Travel : ButtonAt.Y + ButtonSize.Y + Away + Travel);
    const FSlateRect Rect(At.X, At.Y, At.X + Size.X, At.Y + Size.Y);
    ShopPaint::FPaint Paint{OutDrawElements, LayerId, AllottedGeometry, Opacity * In};
    ShopPaint::Glow(Paint, Rect, P.PopShadow, Radius);
    ShopPaint::Glow(Paint, Rect, P.PopGlow, Radius);
    ++Paint.Layer;
    // The caret is a square turned 45 degrees, half of it behind the pop.
    const FVector2D Tip(Rect.Right - Size.X * CaretFromRight, Float.bAbove ? Rect.Bottom : Rect.Top);
    const double Half = Caret * UE_INV_SQRT_2;
    const FVector2D Diamond[] = {Tip + FVector2D(0., -Half), Tip + FVector2D(Half, 0.), Tip + FVector2D(0., Half), Tip + FVector2D(-Half, 0.)};
    CyberlaneUiBrushes::Polygon(Paint, Diamond, P.RimHi);
    ++Paint.Layer;
    ShopPaint::Box(Paint, Rect, P.PopFill, P.RimHi, 1.f, Radius);
    ++Paint.Layer;
    ShopPaint::Text(Paint, At + FVector2D(PadX, PadY), Words, Font, Style.COk);
    return Paint.Layer;
  }

  FShopEnv* Env = nullptr;
};

// ---- The window.
class SShopWindow final : public SCompoundWidget {
public:
  SLATE_BEGIN_ARGS(SShopWindow) {}
  SLATE_END_ARGS()

  void Construct(const FArguments&, FCyberlaneUiContext* InContext) {
    Env.Ui = InContext;
    SetVisibility(EVisibility::Collapsed);
  }

  /** Once per frame, also while the shop is closed: the frame in which it closes ends what was held and focused. */
  void Update(const FCyberlaneUiContext& Context) {
    const cl::view::Frame& Frame = *Context.Frame;
    const cl::view::Shop& Shop = Frame.shop;
    if (!Shop.open) {
      if (bOpen) Close();
      return;
    }
    // Every size of the window follows the viewport: when it changes (or the window becomes the build-order editor's)
    // the window is made again; the rows' state is the client's and comes back with the next frame.
    const bool bOrders = Frame.orderEditor.open;
    if (!Root || Context.Viewport != BuiltFor || bOrders != Env.bOrderEditor) {
      BuiltFor = Context.Viewport;
      Env.bOrderEditor = bOrders;
      Build();
    }
    Env.Now = Frame.now;
    Env.bPending = Shop.checkout.phase != cl::view::CheckoutPhase::Idle;
    if (!bOpen) Open();

    const ShopView View = bOrders ? ShopView::Sheet : Shop.view;
    if (View != ShownView || bFirstFrame) ShowView(View);
    UpdateBars(Frame);
    if (View == ShopView::Sheet) {
      if (bOrders) {
        OrderColumn->Update(Frame);
      } else {
        Hero->Update(Shop.hero);
      }
      Body->Update(Shop.body);
      Programs->Update(Shop.programs);
      Passives->Update(Shop.passives);
      const cl::view::List<cl::view::ShopRow> Lists[] = {Shop.body, Shop.programs, Shop.passives};
      const cl::view::ShopRow* Inspected = Env.Inspected.empty() ? nullptr : FindRow(Lists[FMath::Clamp(Env.InspectedPanel, 0, 2)], Env.Inspected);
      InspectorCard->Update(Inspected && !Inspected->inspector.title.empty() ? &Inspected->inspector : nullptr, Env.InspectedPanel);
    } else {
      (View == ShopView::EditorList ? EditorList : EditorForm)->Update(Frame);
    }
    Env.Hold.Step(Frame, Context);
    Env.bCursorWanted = false;
    // The first frame's widgets have no layout yet: the focus goes to them in the second.
    if (bFocusPending && !bFirstFrame) {
      bFocusPending = false;
      if (View == ShopView::Sheet) {
        CloseButton->TakeFocus();
      } else {
        (View == ShopView::EditorList ? EditorList : EditorForm)->TakeFocus();
      }
    }
    bFirstFrame = false;
  }

  virtual bool SupportsKeyboardFocus() const override { return true; }

private:
  // ---- Building.
  void Build() {
    const FCyberlaneUiContext& Ui = *Env.Ui;
    Env.Hold.End();
    Env.Float = FShopFloat();
    Env.Inspected.clear();
    ShownView = ShopView::Sheet;
    bFirstFrame = true;
    const bool bOrders = Env.bOrderEditor;

    // The centring box and the shell in it.
    const float PadY = Env.Vh(46.f, 7.2f, 84.f);
    const float PadX = Ui.Viewport.X <= 1080. ? 24.f : Env.Vw(56.f, 6.4f, 132.f);
    const float Width = FMath::Min(static_cast<float>(Ui.Viewport.X) - 2.f * PadX, MaxWidth);
    const float Height = FMath::Min(static_cast<float>(Ui.Viewport.Y) - 2.f * (Ui.Viewport.X <= 1080. ? 36.f : PadY), MaxHeight);
    const FMargin WindowPadding(Env.Vw(12.f, 1.15f, 19.f), Env.Vh(9.f, 1.f, 15.f), Env.Vw(12.f, 1.15f, 19.f), Env.Vh(7.f, 0.8f, 12.f));
    const float ContentWidth = Width - 2.f * FrameWidth - WindowPadding.Left - WindowPadding.Right;
    const float LeftColumn = Ui.Viewport.X <= 1080. ? 204.f : FMath::Clamp(ContentWidth * 0.236f, 232.f, 358.f);
    const float ColumnGap = Env.Vw(9.f, 0.9f, 15.f);
    const float RowGap = Env.Vh(4.f, 0.5f, 7.f);

    // The left column: the hero, or the build-order editor's column in its place.
    TSharedRef<SWidget> Left = SNullWidget::NullWidget;
    if (bOrders) {
      OrderColumn = ShopViews::MakeOrderColumn(Env);
      Left = OrderColumn.ToSharedRef();
      Hero.Reset();
    } else {
      Left = SAssignNew(Hero, SHero).Env(&Env);
      OrderColumn.Reset();
    }
    EditorList = ShopViews::MakeEditorList(Env);
    EditorForm = ShopViews::MakeEditorForm(Env);

    const float GridGap = Env.Vw(8.f, 0.85f, 14.f);
    const float PanelGap = Env.Vw(8.f, 0.8f, 12.f);
    // The sheet grid: the body beside Programs over passives, the inspector floating over all three.
    const TSharedRef<SWidget> Sheet =
        SNew(SOverlay) +
        SOverlay::Slot()[
            SNew(SHorizontalBox) +
            SHorizontalBox::Slot().FillWidth(1.12f).Padding(0.f, 0.f, GridGap, 0.f)[
                SAssignNew(Body, SSheetPanel).Env(&Env).Panel(0).Title(FText::FromString(TEXT("Body"))).Icon(TEXT("atlas:extra:0-2"))] +
            SHorizontalBox::Slot().FillWidth(0.96f)[
                // Programs over Passives; the grip between them is the player's (SheetSplit.h).
                SNew(SSheetSplit)
                    .Env(&Env)
                    .Gap(PanelGap)
                    .Top()[SAssignNew(Programs, SSheetPanel).Env(&Env).Panel(1).Title(FText::FromString(TEXT("Programs"))).Icon(TEXT("atlas:base:0-2"))]
                    .Bottom()[SAssignNew(Passives, SSheetPanel).Env(&Env).Panel(2).Title(FText::FromString(TEXT("Passives"))).Icon(TEXT("atlas:extra:2-2"))]]] +
        SOverlay::Slot()[SAssignNew(InspectorCard, SShopInspector).Env(&Env)];

    // The right column: top bar, the middle that switches between the sheet and the editor's views, footer.
    const TSharedRef<SWidget> Right =
        SNew(SVerticalBox) + SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, RowGap)[MakeTopBar()] +
        SVerticalBox::Slot().FillHeight(1.f).Padding(0.f, 0.f, 0.f, RowGap)[
            SAssignNew(Middle, SWidgetSwitcher) + SWidgetSwitcher::Slot()[Sheet] + SWidgetSwitcher::Slot()[EditorList.ToSharedRef()] +
            SWidgetSwitcher::Slot()[EditorForm.ToSharedRef()]] +
        SVerticalBox::Slot().AutoHeight()[MakeFooter()];

    ChildSlot[SAssignNew(Root, SOverlay) + SOverlay::Slot()[SNew(SBackdrop).IsVoid(bOrders)] +
              SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center)[
                  SNew(SBox).WidthOverride(Width).HeightOverride(Height)[
                      SNew(SOverlay) + SOverlay::Slot()[SNew(SShellGlow).Env(&Env)] +
                      SOverlay::Slot()[
                          SAssignNew(Shell, SShell).Env(&Env).Padding(WindowPadding)[
                              SNew(SHorizontalBox) +
                              SHorizontalBox::Slot().AutoWidth().Padding(0.f, 0.f, ColumnGap, 0.f)[SAssignNew(LeftBox, SBox).WidthOverride(LeftColumn)[Left]] +
                              SHorizontalBox::Slot().FillWidth(1.f)[Right]]]]] +
              SOverlay::Slot()[SNew(SFloatLayer).Env(&Env)]];
  }

  TSharedRef<SWidget> MakeTopBar() {
    const FCyberlaneUiContext& Ui = *Env.Ui;
    const FShopPalette& P = FShopPalette::Get();
    const FCyberlaneUiStyle& Style = Env.Style();
    constexpr float BarGap = 8.f, SearchMax = 320.f, ClearSide = 20.f, ClearPx = 14.f, DotSide = 7.f, AccessTracking = 0.08f;
    const float AutoBuyChars = 34.f;
    const FShopButtonLook Link = ShopParts::EditorLinkLook(Ui);
    // The close: a square of terminal metal.
    FShopButtonLook CloseLook;
    const float CloseSide = Env.Vw(26.f, 2.f, 32.f);
    CloseLook.Normal = {FLinearColor::Transparent, P.Rim, Style.CAccent};
    CloseLook.Hovered = {FLinearColor::Transparent, Style.TerminalBlue, Style.CInk};
    CloseLook.Disabled = CloseLook.Selected = CloseLook.Normal;
    CloseLook.NormalGradient = &Style.TerminalCell;
    CloseLook.bTerminalEdge = true;
    CloseLook.Radius = 3.f;
    CloseLook.MinSize = FVector2D(CloseSide, CloseSide);
    CloseLook.Font = Style.Text(Env.Vw(16.f, 1.25f, 21.f));
    // The build-order editor's `Save build order`: the link look with a quiet accent border and accent text.
    FShopButtonLook SaveLook = Link;
    SaveLook.Normal.Line = Style.CAccentDim;
    SaveLook.Normal.Ink = Style.CAccent;

    const TSharedRef<SHorizontalBox> Bar = SNew(SHorizontalBox);
    // The filter with its clear button inside its right edge.
    Bar->AddSlot().FillWidth(1.f).HAlign(HAlign_Left).VAlign(VAlign_Center)[
        SAssignNew(SearchBox, SBox).WidthOverride(SearchMax)[
            SNew(SOverlay) +
            SOverlay::Slot()[
                SAssignNew(Search, SShopField)
                    .Context(&Ui)
                    .HintText(FText::FromString(TEXT("Filter stats, programs, effects, descriptions…")))
                    .Padding(FMargin(9.f, 0.f, 26.f, 0.f))
                    .MinHeight(Env.Vh(22.f, 2.5f, 28.f))
                    .Radius(3.f)
                    .FontPx(Env.Vw(11.f, 0.74f, 13.f))
                    .Fill(P.Inset)
                    .Border(P.Line)
                    .FocusedBorder(Style.TerminalBlue)
                    .FocusedRing(P.SearchFocusRing)
                    .OnTextChanged_Lambda([this](const FString& Text) { Env.Send(cl::view::ShopSearch{std::string(TCHAR_TO_UTF8(*Text))}); })
                    // Escape in the filter closes the shop (kept as the browser had it).
                    .OnEscape_Lambda([this] { Env.SendClose(); })
                    // Arrow Down: the cursor goes to the first row of the sheet.
                    .OnArrowDown_Lambda([this] { Env.MoveCursor(cl::view::ShopFocusRow{}, false); })] +
            SOverlay::Slot().HAlign(HAlign_Right).VAlign(VAlign_Center).Padding(0.f, 0.f, 4.f, 0.f)[
                SAssignNew(ClearButton, SShopButton)
                    .Context(&Ui)
                    .Look(ShopParts::GlyphLook(Ui, ClearSide, ClearPx, Style.CInk2, Style.CInk))
                    .Text(FText::FromString(TEXT("×")))
                    .IsFocusable(false)
                    .OnClicked_Lambda([this] {
                      Env.Send(cl::view::ShopSearch{});
                      Search->Show({});
                      Search->TakeFocus(false);
                    })]]];
    CyberlaneTooltip::SetText(*ClearButton, FText::FromString(TEXT("Clear filter")));

    // The access label: a dot and the view's words.
    Bar->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(BarGap, 0.f, 0.f, 0.f)[
        SNew(SHorizontalBox) +
        SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 6.f, 0.f)[
            SNew(SBox).WidthOverride(DotSide).HeightOverride(DotSide)[SAssignNew(AccessDot, SShopBox)]] +
        SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[
            SAssignNew(Access, SShopLabel).Font(Style.Text(Env.Vw(10.f, 0.72f, 12.f), 700, AccessTracking)).TransformPolicy(ETextTransformPolicy::ToUpper)]];
    bAccessStyled = false;

    if (Env.bOrderEditor) {
      Bar->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(BarGap, 0.f, 0.f, 0.f)[
          SNew(SShopButton).Context(&Ui).Look(SaveLook).Text(FText::FromString(TEXT("Save build order"))).OnClicked_Lambda([this] {
            Env.Send(cl::view::OrderSave{});
          })];
      AutoBuy.Reset();
      EditorButton.Reset();
    } else {
      Bar->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(BarGap, 0.f, 0.f, 0.f)[
          SAssignNew(AutoBuy, SShopButton)
              .Context(&Ui)
              .Look(Link)
              .MaxTextWidth(AutoBuyChars * Link.Font.Size * 96.f / 72.f * 0.55f)
              .Visibility(EVisibility::Collapsed)
              .OnClicked_Lambda([this] { Env.Send(cl::view::AutoBuyToggle{}); })];
      Bar->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(BarGap, 0.f, 0.f, 0.f)[
          SAssignNew(EditorButton, SShopButton).Context(&Ui).Look(Link).Text(FText::FromString(TEXT("Advanced editor"))).OnClicked_Lambda([this] {
            Env.Send(cl::view::EditorOpen{ShownView == ShopView::Sheet});
          })];
      bAutoBuyPaused = false;
      bEditorLabelIsOpen = true;
    }
    Bar->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(BarGap, 0.f, 0.f, 0.f)[
        SAssignNew(CloseButton, SShopButton).Context(&Ui).Look(CloseLook).Text(FText::FromString(TEXT("×"))).OnClicked_Lambda([this] { Env.SendClose(); })];
    if (Env.bOrderEditor) CyberlaneTooltip::SetText(*CloseButton, FText::FromString(TEXT("Close without saving (Esc)")));
    CloseKey = CyberlaneUiText::FKept();
    return SNew(SBox).MinDesiredHeight(Env.Vh(24.f, 2.6f, 30.f)).VAlign(VAlign_Center)[Bar];
  }

  TSharedRef<SWidget> MakeFooter() {
    const FCyberlaneUiStyle& Style = Env.Style();
    constexpr float FooterLeast = 15.f, StatusLeast = 14.f, FooterGap = 12.f;
    const TCHAR* Hints = Env.bOrderEditor ? TEXT("Buy in the order the match should buy · − takes the last such step back · reference prices")
                                          : TEXT("↑↓ Navigate · + / − Step · / Filter · Esc Close");
    bStatusBad = false;
    return SNew(SBox).MinDesiredHeight(FooterLeast).Padding(FMargin(2.f, 1.f, 2.f, 0.f))[
        SNew(SHorizontalBox) +
        SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center).Padding(0.f, 0.f, FooterGap, 0.f)[
            SNew(SBox).MinDesiredHeight(StatusLeast).VAlign(VAlign_Center)[
                SAssignNew(Status, SShopLabel)
                    .Font(Style.Text(Env.Vw(10.5f, 0.7f, 12.f), 600))
                    .ColorAndOpacity(Style.CAccent)
                    .OverflowPolicy(ETextOverflowPolicy::Ellipsis)]] +
        SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[
            SNew(STextBlock).Text(FText::FromString(Hints)).Font(Style.Text(Env.Vw(9.5f, 0.64f, 11.f))).ColorAndOpacity(Style.CInk3)]];
  }

  // ---- Following the frame.
  void UpdateBars(const cl::view::Frame& Frame) {
    const cl::view::Shop& Shop = Frame.shop;
    const FShopPalette& P = FShopPalette::Get();
    const FCyberlaneUiStyle& Style = Env.Style();
    // What the player types stands in the field already; the view's text arrives from outside it.
    if (!Search->HasFocus()) Search->Show(Shop.query);
    ClearButton->SetVisibility(Search->IsEmpty() ? EVisibility::Collapsed : EVisibility::Visible);

    Access->Show(Shop.access);
    if (!bAccessStyled || bAccessOpen != Shop.canShop) {
      bAccessStyled = true;
      bAccessOpen = Shop.canShop;
      constexpr float DotRadius = 3.5f;
      FShopBoxLook Dot;
      Dot.Fill = Shop.canShop ? Style.COk : Style.CWarn;
      Dot.Glow = Shop.canShop ? &P.AccessDotOk : &P.AccessDotWarn;
      Dot.Round(DotRadius);
      AccessDot->SetLook(Dot);
      Access->SetColorAndOpacity(Shop.canShop ? Style.CAccent : Style.CWarn);
    }

    if (AutoBuy) {
      AutoBuy->SetVisibility(Shop.autoBuy.empty() ? EVisibility::Collapsed : EVisibility::Visible);
      AutoBuy->Show(Shop.autoBuy);
      AutoBuy->ShowTip(Shop.autoBuyTip);
      AutoBuy->SetEnabled(!Shop.autoBuyDone);
      if (bAutoBuyPaused != Shop.autoBuyPaused) {
        bAutoBuyPaused = Shop.autoBuyPaused;
        FShopButtonLook Look = ShopParts::EditorLinkLook(*Env.Ui);
        if (bAutoBuyPaused) Look.Normal.Line = Look.Normal.Ink = Style.CWarn;
        AutoBuy->SetLook(Look);
      }
    }
    if (EditorButton && (ShownView == ShopView::Sheet) != bEditorLabelIsOpen) {
      bEditorLabelIsOpen = ShownView == ShopView::Sheet;
      EditorButton->SetText(FText::FromString(bEditorLabelIsOpen ? TEXT("Advanced editor") : TEXT("‹ Back to sheet")));
    }
    // "Close (P)": the key's name comes from the bindings.
    if (!Env.bOrderEditor) {
      const cl::view::Setting* Key = Binding(Frame, "shop");
      const cl::view::Text Code = Key ? Key->key : cl::view::Text();
      const bool bShift = Key && Key->shift;
      if (CloseKey.Set(Code) || bShift != bCloseShift) {
        bCloseShift = bShift;
        ShopKey = CyberlaneUiText::String(Code);
        const FText Label = CyberlaneKeyMap::Label(Code, bShift);
        CyberlaneTooltip::SetText(*CloseButton, Label.IsEmpty() ? FText::FromString(TEXT("Close")) : FText::Format(FText::FromString(TEXT("Close ({0})")), Label));
      }
    }

    // The footer's status: the checkout's in the match, the build-order editor's own message there.
    const bool bBad = !Env.bOrderEditor && Shop.checkout.bad;
    Status->Show(Env.bOrderEditor ? Frame.orderEditor.message : Shop.checkout.message);
    if (bBad != bStatusBad) {
      bStatusBad = bBad;
      Status->SetColorAndOpacity(bBad ? Style.CBad : Style.CAccent);
    }
  }

  void ShowView(ShopView View) {
    // Leaving the sheet releases a held button and hides the inspector at once; leaving the form drops its menu.
    Env.Hold.End();
    Env.Float = FShopFloat();
    InspectorCard->HideNow();
    if (ShownView == ShopView::EditorProgram && View != ShopView::EditorProgram) EditorForm->Leave();
    const bool bChanged = View != ShownView;
    ShownView = View;
    Middle->SetActiveWidgetIndex(View == ShopView::Sheet ? 0 : View == ShopView::EditorList ? 1 : 2);
    // The editor's views have one column: no hero, no filter.
    const bool bSheet = View == ShopView::Sheet;
    LeftBox->SetVisibility(bSheet ? EVisibility::SelfHitTestInvisible : EVisibility::Collapsed);
    SearchBox->SetVisibility(bSheet ? EVisibility::SelfHitTestInvisible : EVisibility::Hidden);
    if (bChanged) bFocusPending = true;
  }

  void Open() {
    bOpen = true;
    SetVisibility(EVisibility::SelfHitTestInvisible);
    // Where the focus was comes back when the shop closes.
    FocusBefore = FSlateApplication::Get().GetKeyboardFocusedWidget();
    bFocusPending = true;
  }

  void Close() {
    bOpen = false;
    Env.Hold.End();
    Env.Float = FShopFloat();
    Env.Inspected.clear();
    if (Root) {
      InspectorCard->HideNow();
      EditorForm->Leave();
    }
    SetVisibility(EVisibility::Collapsed);
    const TSharedPtr<SWidget> Focused = FSlateApplication::Get().GetKeyboardFocusedWidget();
    if (Focused && IsInside(Focused.Get(), *this)) {
      if (const TSharedPtr<SWidget> Before = FocusBefore.Pin()) {
        FSlateApplication::Get().SetKeyboardFocus(Before, EFocusCause::SetDirectly);
      } else {
        FSlateApplication::Get().SetAllUserFocusToGameViewport();
      }
    }
    FocusBefore.Reset();
  }

  // ---- Keys: everything typed while the focus is in the window ends here; nothing reaches the game.
  virtual FReply OnKeyDown(const FGeometry&, const FKeyEvent& Event) override {
    const FKey Key = Event.GetKey();
    if (Key == EKeys::Escape) {
      // The editor's add menu closes first; else the shop (the build-order editor without a question).
      SShopView* Editor = ShownView == ShopView::EditorProgram ? EditorForm.Get() : nullptr;
      if (!Editor || !Editor->CloseOnEscape()) Env.SendClose();
      return FReply::Handled();
    }
    if (Key == EKeys::Tab) {
      // Tab walks the window's controls and wraps at its ends (OnNavigation).
      return FReply::Handled().SetNavigation(Event.IsShiftDown() ? EUINavigation::Previous : EUINavigation::Next, ENavigationGenesis::Keyboard);
    }
    // The shop key closes the shop. A text field keeps every key, so this never fires while one has the focus.
    if (!Env.bOrderEditor && !Event.IsRepeat() && !ShopKey.IsEmpty() && CyberlaneKeyMap::CodeOf(Key) == ShopKey && Event.IsShiftDown() == bCloseShift) {
      Env.Send(cl::view::ShopToggle{false});
    }
    return FReply::Handled();
  }
  virtual FReply OnKeyUp(const FGeometry&, const FKeyEvent&) override { return FReply::Handled(); }
  virtual FReply OnKeyChar(const FGeometry&, const FCharacterEvent& Event) override {
    // `/` anywhere in the sheet outside a text field: into the filter with its text selected.
    if (Event.GetCharacter() == TEXT('/') && ShownView == ShopView::Sheet) Search->TakeFocus(true);
    return FReply::Handled();
  }
  virtual FNavigationReply OnNavigation(const FGeometry&, const FNavigationEvent&) override { return FNavigationReply::Wrap(); }

  // ---- A build order dragged onto the build-order editor: the window shows its dashed outline and takes the drop.
  virtual void OnDragEnter(const FGeometry&, const FDragDropEvent& Event) override {
    if (Shell && Env.bOrderEditor && OrderShare::IsShareDrag(Event)) Shell->SetIsDropTarget(true);
  }
  virtual void OnDragLeave(const FDragDropEvent&) override {
    if (Shell) Shell->SetIsDropTarget(false);
  }
  virtual FReply OnDragOver(const FGeometry&, const FDragDropEvent& Event) override {
    return Env.bOrderEditor && OrderShare::IsShareDrag(Event) ? FReply::Handled() : FReply::Unhandled();
  }
  virtual FReply OnDrop(const FGeometry&, const FDragDropEvent& Event) override {
    if (!Shell || !Env.bOrderEditor || !OrderShare::IsShareDrag(Event)) return FReply::Unhandled();
    Shell->SetIsDropTarget(false);
    OrderShare::Drop(Event, *Env.Ui);
    return FReply::Handled();
  }
  virtual const FSlateBrush* GetFocusBrush() const override { return nullptr; }

  FShopEnv Env;
  FVector2D BuiltFor = FVector2D::ZeroVector;
  TSharedPtr<SOverlay> Root;
  TSharedPtr<SShell> Shell;
  TSharedPtr<SBox> LeftBox, SearchBox;
  TSharedPtr<SHero> Hero;
  TSharedPtr<SShopView> OrderColumn, EditorList, EditorForm;
  TSharedPtr<SWidgetSwitcher> Middle;
  TSharedPtr<SSheetPanel> Body, Programs, Passives;
  TSharedPtr<SShopInspector> InspectorCard;
  // Top bar and footer.
  TSharedPtr<SShopField> Search;
  TSharedPtr<SShopButton> ClearButton, AutoBuy, EditorButton, CloseButton;
  TSharedPtr<SShopBox> AccessDot;
  TSharedPtr<SShopLabel> Access, Status;
  CyberlaneUiText::FKept CloseKey;
  FString ShopKey;
  bool bCloseShift = false;
  bool bAccessStyled = false, bAccessOpen = false;
  bool bAutoBuyPaused = false;
  bool bEditorLabelIsOpen = true;
  bool bStatusBad = false;
  // The window's own state.
  ShopView ShownView = ShopView::Sheet;
  bool bOpen = false;
  bool bFirstFrame = true;
  bool bFocusPending = false;
  TWeakPtr<SWidget> FocusBefore;
};
}  // namespace
}  // namespace ShopWindow

CYBERLANE_REGISTER(Screen, Shop) {
  constexpr int32 ShopLayer = 20;
  FCyberlaneScreenEntry Entry;
  Entry.Layer = ShopLayer;
  Entry.Make = [](FCyberlaneUiContext& Context) -> TSharedRef<SWidget> { return SNew(ShopWindow::SShopWindow, &Context); };
  // Always "shown" to the host: the window needs the frame in which the shop closes (a held button is released, the
  // focus goes back); it collapses itself while Shop::open is false and takes no pointer then.
  Entry.Shown = [](const cl::view::Frame&) { return true; };
  Entry.Update = [](SWidget& Screen, const FCyberlaneUiContext& Context) { static_cast<ShopWindow::SShopWindow&>(Screen).Update(Context); };
  Registry.Add(TEXT("Shop"), MoveTemp(Entry));
}
