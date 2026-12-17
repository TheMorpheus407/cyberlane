// One player's card on the loading screen: portrait, figure, name, progress bar, state label.
// Design: docs/unreal/modules/ui/menus.md, section LoadingCard.cpp. Browser reference (the later loading screen):
// game/loading/loadingView.ts:48-61, 73-80, loadingModel.ts:112-120, ui/loading.css:79-136.
#include "MenuParts.h"
#include "MenuPieces.h"

#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"

namespace LoadingCard {

/** The size rule by seats per team: clamp(Min, Vw vw, Max) wide, 3 : 4, at most MaxVh of the height. */
struct FSizeRule {
  float Min, Vw, Max, MaxVh;
};
constexpr FSizeRule OneSeat{180.f, 19.f, 320.f, 54.f}, TwoSeats{150.f, 16.f, 270.f, 46.f}, MoreSeats{130.f, 14.f, 240.f, 34.f};
constexpr float HeightPerWidth = 4.f / 3.f;
constexpr float SideBorder = 1.f, TopBorder = 3.f, OwnFrame = 2.f, BarHeight = 4.f, Cut = 10.f;
constexpr float PortraitFromTop = 0.12f;
constexpr float PlateScrimAt = 0.45f;
constexpr float FigurePx = 17.f, FigureTracking = 0.05f, LabelTracking = 0.06f;
constexpr float BarSeconds = 0.16f, DimSeconds = 0.24f;
constexpr float DimSaturation = 0.35f, DimBrightness = 0.62f;
constexpr float LoadingCap = 0.99f;  // a card that still loads never shows 100

/** A value that moves to each new target over a fixed time (a CSS transition). */
struct FEased {
  float From = 0.f, To = 0.f, Shown = 0.f, T = 1.f;
  bool bSet = false;
  /** Returns true while the shown value moves. Eased: the style's curve; else linear. */
  bool Step(float Target, float Delta, float Seconds, const FCyberlaneUiStyle* Eased) {
    if (!bSet) {
      bSet = true;
      From = To = Shown = Target;
      return true;
    }
    if (Target != To) {
      From = Shown;
      To = Target;
      T = 0.f;
    }
    if (T >= 1.f) return false;
    T = FMath::Min(1.f, T + Delta / Seconds);
    Shown = FMath::Lerp(From, To, Eased ? Eased->Ease(T) : T);
    return true;
  }
};

class SLoadingCard final : public CyberlaneMenu::SCyberlaneLoadingCard {
public:
  SLATE_BEGIN_ARGS(SLoadingCard) {}
  SLATE_END_ARGS()

  void Construct(const FArguments&, const FCyberlaneUiContext& Context) {
    const FCyberlaneUiStyle& Style = *Context.Style;
    SetVisibility(EVisibility::HitTestInvisible);
    Figure.Block = CyberlaneMenu::Display(Context, FigurePx, FigureTracking, Style.CInk);
    Figure.bUpper = true;
    Name.Block = CyberlaneMenu::Text(Context, Style.TSmall, 400, Style.CInk2);
    Name.Block->SetOverflowPolicy(ETextOverflowPolicy::Ellipsis);
    State.Block = SNew(STextBlock).Font(Style.Mono(Style.TMicro, 700, LabelTracking)).ColorAndOpacity(Style.CInk);
    State.bUpper = true;

    const FLinearColor Scrim = Style.HudScrim, Void = Style.CVoid;
    const FCyberlaneUiGradient Plate = CyberlaneMenu::Ramp(180.f, {{0.f, Scrim.CopyWithNewOpacity(0.f)}, {PlateScrimAt, Scrim}, {1.f, Void}});
    ChildSlot[
      SAssignNew(Size, SBox)[
        SNew(CyberlaneMenu::SCyberlaneMenuBox)
          .Paint([this](const CyberlaneUiBrushes::FPaint& Paint) { return PaintGround(Paint); })
          .Padding(FMargin(SideBorder, TopBorder, SideBorder, SideBorder))
          [
            SNew(SOverlay)
            + SOverlay::Slot()[
              SAssignNew(Portrait, CyberlaneMenu::SCyberlaneMenuPicture)
                .Anchor(FVector2D(0.5, PortraitFromTop))
                .Cut(Cut - SideBorder - TopBorder)
            ]
            + SOverlay::Slot().VAlign(VAlign_Bottom)[
              SNew(CyberlaneMenu::SCyberlaneMenuBox)
                .Paint([Plate](const CyberlaneUiBrushes::FPaint& Paint) { return CyberlaneUiBrushes::Gradient(Paint, Plate); })
                .Padding(FMargin(Style.S2, Style.S6, Style.S2, 14.f))
                [
                  SNew(SVerticalBox)
                  + SVerticalBox::Slot().AutoHeight()[Figure.Block.ToSharedRef()]
                  + SVerticalBox::Slot().AutoHeight().Padding(0.f, 2.f, 0.f, 0.f)[Name.Block.ToSharedRef()]
                ]
            ]
            + SOverlay::Slot().VAlign(VAlign_Bottom)[
              SNew(SBox).HeightOverride(BarHeight)[
                SNew(CyberlaneMenu::SCyberlaneMenuCanvas).Paint([this](const CyberlaneUiBrushes::FPaint& Paint) { return PaintBar(Paint); })
              ]
            ]
            + SOverlay::Slot().HAlign(HAlign_Right).VAlign(VAlign_Top).Padding(Style.S2 - SideBorder, Style.S2 - TopBorder, Style.S2 - SideBorder, 0.f)[
              SNew(CyberlaneMenu::SCyberlaneMenuBox)
                .Paint([Scrim](const CyberlaneUiBrushes::FPaint& Paint) { return CyberlaneUiBrushes::Fill(Paint, Scrim); })
                .Padding(FMargin(6.f, 2.f))[State.Block.ToSharedRef()]
            ]
            + SOverlay::Slot()[
              SNew(CyberlaneMenu::SCyberlaneMenuCanvas).Paint([this](const CyberlaneUiBrushes::FPaint& Paint) { return PaintOwnFrame(Paint); })
            ]
          ]
      ]
    ];
  }

  virtual void Show(const FCyberlaneUiContext& Context, const cl::view::LoadingSeat& Seat, int32 PerTeam) override {
    const FCyberlaneUiStyle& Style = *Context.Style;
    const FSizeRule& Rule = PerTeam <= 1 ? OneSeat : PerTeam == 2 ? TwoSeats : MoreSeats;
    const float Width = FCyberlaneUiScale::Clamp(Rule.Min, Context.Scale.Vw(Rule.Vw), Rule.Max);
    const float Height = FMath::Min(Width * HeightPerWidth, Context.Scale.Vh(Rule.MaxVh));
    if (Width != ShownSize.X || Height != ShownSize.Y) {
      ShownSize = FVector2D(Width, Height);
      Size->SetWidthOverride(Width);
      Size->SetHeightOverride(Height);
    }
    if (Figure.Show(Seat.figure)) Portrait->SetPath(CyberlaneMenu::PicturePath(CyberlaneMenu::EPicture::Portrait, Seat.figure));
    Name.Show(Seat.name);
    State.Show(Seat.label);
    // The table of states: a bot and a ready human are full; a human who loads is dimmed and stays below 100.
    const bool bDone = Seat.bot || Seat.ready;
    const FLinearColor StateInk = Seat.bot ? Style.CInk : Seat.ready ? Style.COk : Seat.late ? Style.CWarn : Style.CInk;
    State.Block->SetColorAndOpacity(StateInk);
    const float Delta = static_cast<float>(Context.Frame->delta);
    const float Share = bDone ? 1.f : FMath::Min(LoadingCap, FMath::FloorToFloat(Seat.progress * 100.f) / 100.f);
    const bool bBarMoved = Bar.Step(Share, Delta, BarSeconds, nullptr);
    if (Dim.Step(bDone ? 0.f : 1.f, Delta, DimSeconds, &Style)) {
      Portrait->SetDim(FMath::Lerp(1.f, DimSaturation, Dim.Shown), FMath::Lerp(1.f, DimBrightness, Dim.Shown));
    }
    const FLinearColor NewTeam = Style.TeamColour(Seat.team);
    if (bBarMoved || NewTeam != Team || Seat.own != bOwn) {
      Team = NewTeam;
      bOwn = Seat.own;
      Invalidate(EInvalidateWidgetReason::Paint);
    }
  }

private:
  int32 PaintGround(const CyberlaneUiBrushes::FPaint& Paint) const {
    const FCyberlaneUiStyle& Style = FCyberlaneUiStyle::Get();
    const int32 Top = CyberlaneMenu::PaintCell(Paint, Style.HudBorder);
    // The top border in the team's colour, as far as the cut lets it run.
    const FVector2D Box = Paint.Geometry.GetLocalSize();
    return CyberlaneUiBrushes::FillRect({Paint.Out, Top + 1, Paint.Geometry, Paint.Opacity}, FVector2D::ZeroVector, FVector2D(Box.X - Cut, TopBorder), Team);
  }
  int32 PaintBar(const CyberlaneUiBrushes::FPaint& Paint) const {
    const FVector2D Box = Paint.Geometry.GetLocalSize();
    CyberlaneUiBrushes::Fill(Paint, FCyberlaneUiStyle::Get().HudTrack);
    return CyberlaneUiBrushes::FillRect({Paint.Out, Paint.Layer + 1, Paint.Geometry, Paint.Opacity}, FVector2D::ZeroVector, FVector2D(Box.X * Bar.Shown, Box.Y), Team);
  }
  int32 PaintOwnFrame(const CyberlaneUiBrushes::FPaint& Paint) const {
    return bOwn ? CyberlaneUiBrushes::Outline(Paint, OwnFrame, FCyberlaneUiStyle::Get().TerminalBlue) : Paint.Layer;
  }

  TSharedPtr<SBox> Size;
  TSharedPtr<CyberlaneMenu::SCyberlaneMenuPicture> Portrait;
  CyberlaneMenu::FViewText Figure, Name, State;
  FEased Bar, Dim;
  FVector2D ShownSize = FVector2D::ZeroVector;
  FLinearColor Team = FLinearColor::Transparent;
  bool bOwn = false;
};

}  // namespace LoadingCard

TSharedRef<CyberlaneMenu::SCyberlaneLoadingCard> CyberlaneMenu::MakeLoadingCard(FCyberlaneUiContext& Context) {
  return SNew(LoadingCard::SLoadingCard, Context);
}
