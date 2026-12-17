// The damage of the last 15 seconds before the own death, and the button that brings the panel back.
// Design: docs/unreal/modules/ui/hud.md, section DeathRecap.cpp. Browser reference: game/hud/deathRecap.ts:11-68,
// ui/hud-dialogs.css:87-119.
#include "HudDialog.h"

namespace DeathRecap {

using namespace CyberlaneHudPaint;

// hud-dialogs.css:87-119; px unless said.
constexpr float TopUnits = 83.f;
constexpr float WidthVw = 33.f, WidthPx = 520.f, HeightVh = 58.f;
constexpr float Bezel = 16.f, FramePad = 5.f;
constexpr float PadX = 12.f, TitlePadTop = 6.f, BodyPadTop = 6.f, BodyPadBottom = 10.f;
constexpr float SummaryPadTop = 4.f, SummaryPadBottom = 6.f;
constexpr float TotalUnits = 19.f;
constexpr float CellGap = 6.f, RowPadX = 5.f, RowPadTop = 4.f, GroupPadBottom = 6.f, MomentPadBottom = 4.f;
constexpr float ShareBar = 2.f, ShareFrom = 0.38f;
constexpr float OrderAbove = 10.f, OrderBelow = 4.f;
constexpr float LeastTimeColumn = 40.f, LeastMomentText = 10.f;
constexpr float WhoShare = 1.f, WithShare = 1.25f;
constexpr float BodyLine = 1.4f, LabelLine = 1.2f;
constexpr int32 MostMoments = 12;
constexpr float WheelStep = 48.f;

struct FGroup {
  FCyberlaneHudText Who, With, Value;
  FLinearColor Ink = FLinearColor::White;
  FString WithHits;
  int32 Hits = -1;
  cl::view::Relation Relation = cl::view::Relation::Enemy;
  float Share = 0.f;
};

struct FMoment {
  FCyberlaneHudText Time, Who, With, Amount;
  FLinearColor Ink = FLinearColor::White;
};

/** The reopen button: a tool button with the panel's title. */
const CyberlaneHudDialog::FTool& ReopenTool() {
  static const CyberlaneHudDialog::FTool Tool = [] {
    CyberlaneHudDialog::FTool Reopen;
    Reopen.Text = TEXT("Damage recap");
    return Reopen;
  }();
  return Tool;
}

class SElement final : public SCyberlaneHudDialog {
public:
  virtual void Take(const FCyberlaneUiContext& InContext) override {
    const cl::view::Frame& Frame = *InContext.Frame;
    const cl::view::Recap& Recap = Frame.hud.recap;
    const FCyberlaneUiStyle& Style = *InContext.Style;
    const FCyberlaneUiScale& Scale = InContext.Scale;
    // A new death shows the panel again.
    if (Frame.now < SeenAt || Frame.now - SeenAt > 1.0) bDismissed = false;
    SeenAt = Frame.now;
    Team = Frame.self.team;
    if (bDismissed) {
      const FVector2D Size = CyberlaneHudDialog::ToolSize(InContext, ReopenTool(), PaintedScale());
      Box = FSlateRect(Scale.Edge, Scale.Edge, Scale.Edge + Size.X, Scale.Edge + Size.Y);
      return;
    }
    const float Width = FMath::Min(Scale.Vw(WidthVw), WidthPx);
    const float Inner = Width - (FramePad + 1.f) * 2.f;
    if (Title.Set(Recap.title) || Inner != LaidWidth) {
      LaidWidth = Inner;
      CyberlaneHudDialog::Wrap(Style.Text(Scale.Text), *Title, Inner - PadX * 2.f, PaintedScale(), TitleLines);
    }
    Total.Set(Recap.total);
    Groups.SetNum(static_cast<int32>(Recap.groups.size()), EAllowShrinking::No);
    for (int32 Index = 0; Index < Groups.Num(); ++Index) {
      const cl::view::RecapGroup& From = Recap.groups[Index];
      FGroup& Group = Groups[Index];
      Group.Who.Set(From.who);
      // "<with> x<hits>": the view gives the two apart.
      if (Group.With.Set(From.with) || Group.Hits != From.hits) {
        Group.Hits = From.hits;
        Group.WithHits = FString::Printf(TEXT("%s ×%d"), **Group.With, From.hits);
      }
      Group.Value.Set(From.value);
      Group.Ink = Style.DamageInk(From.damage);
      Group.Relation = From.relation;
      Group.Share = FMath::Clamp(From.share, 0.f, 1.f);
    }
    Moments.SetNum(FMath::Min(MostMoments, static_cast<int32>(Recap.timeline.size())), EAllowShrinking::No);
    for (int32 Index = 0; Index < Moments.Num(); ++Index) {
      const cl::view::RecapMoment& From = Recap.timeline[Index];
      FMoment& Moment = Moments[Index];
      Moment.Time.Set(From.secondsBefore);
      Moment.Who.Set(From.who);
      Moment.With.Set(From.with);
      Moment.Amount.Set(From.amount);
      Moment.Ink = Style.DamageInk(From.damage);
    }

    const float Line = Scale.Text * BodyLine;
    GroupHeight = RowPadTop + Line + GroupPadBottom + 1.f;
    MomentHeight = RowPadTop + FMath::Max(LeastMomentText, Scale.Micro) * BodyLine + MomentPadBottom + 1.f;
    const float LabelHeight = Scale.Micro * LabelLine;
    BodyHeight = BodyPadTop + BodyPadBottom;
    if (Groups.IsEmpty() && Moments.IsEmpty()) {
      BodyHeight += Line;
    } else {
      BodyHeight += SummaryPadTop + TotalUnits * Scale.Unit + SummaryPadBottom + Groups.Num() * GroupHeight;
      if (!Moments.IsEmpty()) BodyHeight += OrderAbove + LabelHeight + OrderBelow + Moments.Num() * MomentHeight;
    }
    const float Fixed = (FramePad + 1.f) * 2.f + CyberlaneHudDialog::HeadHeight(InContext) + TitlePadTop + TitleLines.Num() * Line;
    ViewHeight = FMath::Max(0.f, FMath::Min(BodyHeight, Scale.Vh(HeightVh) - Fixed));
    Scroll = FMath::Clamp(Scroll, 0.f, FMath::Max(0.f, BodyHeight - ViewHeight));
    const float Top = Scale.Edge + TopUnits * Scale.Unit;
    Box = FSlateRect(Scale.Edge, Top, Scale.Edge + Width, Top + Fixed + ViewHeight);
  }

private:
  FSlateRect Inside() const { return FSlateRect(0.f, 0.f, Box.Right - Box.Left, Box.Bottom - Box.Top).InsetBy(FramePad + 1.f); }

  virtual void Draw(const FSurface& Surface) const override {
    const FCyberlaneUiStyle& Style = Surface.Style();
    const FCyberlaneUiScale& Scale = Surface.Scale();
    const FSlateRect Dialog(0.f, 0.f, Box.Right - Box.Left, Box.Bottom - Box.Top);
    if (bDismissed) {
      CyberlaneHudDialog::DrawTool(Surface, Dialog, ReopenTool(), Pointer);
      return;
    }
    Frame(Surface, Dialog, Bezel);
    Fill(Surface, FSlateRect(Dialog.Left, Dialog.Top, Dialog.Right, Dialog.Top + Surface.Hair()), Style.CBad);
    const FSlateRect In = Inside();
    static const FString Heading(TEXT("Damage recap"));
    CyberlaneHudDialog::DrawHead(Surface, In, Heading, false, Pointer);
    Surface.Lift();
    const float Line = Scale.Text * BodyLine;
    float Y = In.Top + CyberlaneHudDialog::HeadHeight(Surface.Context) + TitlePadTop;
    const FInk Soft(Style.Text(Scale.Text), Style.HudInkSoft);
    for (const FString& Wrapped : TitleLines) {
      Text(Surface, FVector2D(In.Left + PadX, Y + Line * 0.5f), Wrapped, Soft, EAlign::Start, EAlign::Centre);
      Y += Line;
    }
    const FSlateRect View(In.Left, Y, In.Right, In.Bottom);
    {
      const CyberlaneHudDialog::FClip Clip(Surface, View);
      DrawBody(Surface, FSlateRect(View.Left + PadX, View.Top + BodyPadTop - Scroll, View.Right - PadX, View.Bottom));
    }
    Surface.Layer += 2;
    CyberlaneHudDialog::DrawScrollThumb(Surface, View, BodyHeight, Scroll);
  }

  void DrawBody(const FSurface& Surface, const FSlateRect& Body) const {
    const FCyberlaneUiStyle& Style = Surface.Style();
    const FCyberlaneUiScale& Scale = Surface.Scale();
    const float Scale_ = Surface.PixelScale();
    const float Line = Scale.Text * BodyLine;
    const int32 Base = Surface.Layer;
    float Y = Body.Top;
    const FInk Soft(Style.Text(Scale.Text), Style.HudInkSoft);
    if (Groups.IsEmpty() && Moments.IsEmpty()) {
      // Stands in the browser's drawing code (deathRecap.ts), not in its model.
      static const FString Nothing(TEXT("No recent damage recorded."));
      Text(Surface, FVector2D(Body.Left, Y + Line * 0.5f), Nothing, Soft, EAlign::Start, EAlign::Centre);
      return;
    }
    // The summary: label and total on one baseline.
    static const FString Taken(TEXT("DAMAGE TAKEN")), Order(TEXT("TIMELINE"));
    const FInk Label(Style.HudLabel(Scale.Micro), Style.HudInkSoft);
    Y += SummaryPadTop;
    const float TotalSize = TotalUnits * Scale.Unit;
    Text(Surface, FVector2D(Body.Right, Y + TotalSize * 0.5f), *Total, FInk(Style.Mono(TotalSize, 700), Style.CBad), EAlign::End, EAlign::Centre);
    Text(Surface, FVector2D(Body.Left, Y + TotalSize * 0.62f), Taken, Label, EAlign::Start, EAlign::Centre);
    Y += TotalSize + SummaryPadBottom;

    const FSlateFontInfo WhoFont = Style.Text(Scale.Text, 650), Mono = Style.Mono(Scale.Text);
    float AmountWidth = 0.f;
    for (const FGroup& Group : Groups) AmountWidth = FMath::Max(AmountWidth, static_cast<float>(Measure(Mono, *Group.Value, Scale_).X));
    const float GroupRoom = Body.Right - Body.Left - RowPadX * 2.f - AmountWidth - CellGap * 2.f;
    const float GroupWho = GroupRoom * WhoShare / (WhoShare + WithShare);
    for (const FGroup& Group : Groups) {
      const FSlateRect Row(Body.Left, Y, Body.Right, Y + GroupHeight - 1.f);
      const FLinearColor& Ink = Group.Ink;
      Surface.Layer = Base;
      Gradient(Surface, Row, Style.TerminalCell);
      Surface.Lift();
      Fill(Surface, FSlateRect(Row.Left, Row.Bottom, Row.Right, Row.Bottom + 1.f), Style.HudSurface);
      Blend(Surface, FSlateRect(Row.Left, Row.Bottom - ShareBar, Row.Left + (Row.Right - Row.Left) * Group.Share, Row.Bottom),
            FCyberlaneUiStyle::Mix(Ink, ShareFrom, Style.HudInset), Ink);
      const FSlateRect Cells(Row.Left + RowPadX, Row.Top + RowPadTop, Row.Right - RowPadX, Row.Top + RowPadTop + Line);
      const FLinearColor WhoInk = RelationColour(Surface.Context, Group.Relation, Team, Style.CInk);
      TextIn(Surface, FSlateRect(Cells.Left, Cells.Top, Cells.Left + GroupWho, Cells.Bottom), *Group.Who, FInk(WhoFont, WhoInk));
      TextIn(Surface, FSlateRect(Cells.Left + GroupWho + CellGap, Cells.Top, Cells.Right - AmountWidth - CellGap, Cells.Bottom), Group.WithHits, Soft);
      TextIn(Surface, Cells, *Group.Value, FInk(Mono, Ink), EAlign::End, false);
      Y += GroupHeight;
    }
    if (Moments.IsEmpty()) return;
    Y += OrderAbove;
    const float LabelHeight = Scale.Micro * LabelLine;
    Text(Surface, FVector2D(Body.Left, Y + LabelHeight * 0.5f), Order, Label, EAlign::Start, EAlign::Centre);
    Y += LabelHeight + OrderBelow;

    const float Small = FMath::Max(LeastMomentText, Scale.Micro);
    const FSlateFontInfo SmallMono = Style.Mono(Small), SmallText = Style.Text(Small), SmallWho = Style.Text(Small, 650);
    float TimeWidth = LeastTimeColumn, HitWidth = 0.f;
    for (const FMoment& Moment : Moments) {
      TimeWidth = FMath::Max(TimeWidth, static_cast<float>(Measure(SmallMono, *Moment.Time, Scale_).X));
      HitWidth = FMath::Max(HitWidth, static_cast<float>(Measure(SmallMono, *Moment.Amount, Scale_).X));
    }
    const float MomentRoom = Body.Right - Body.Left - RowPadX * 2.f - TimeWidth - HitWidth - CellGap * 3.f;
    const float MomentWho = MomentRoom * WhoShare / (WhoShare + WithShare);
    for (const FMoment& Moment : Moments) {
      const FSlateRect Row(Body.Left, Y, Body.Right, Y + MomentHeight - 1.f);
      Surface.Layer = Base;
      Fill(Surface, Row, Style.HudRaised);
      Fill(Surface, FSlateRect(Row.Left, Row.Bottom, Row.Right, Row.Bottom + 1.f), Style.HudSurface);
      Surface.Lift();
      const FSlateRect Cells(Row.Left + RowPadX, Row.Top, Row.Right - RowPadX, Row.Bottom);
      const float WhoLeft = Cells.Left + TimeWidth + CellGap;
      TextIn(Surface, FSlateRect(Cells.Left, Cells.Top, Cells.Left + TimeWidth, Cells.Bottom), *Moment.Time, FInk(SmallMono, Style.HudInkSoft), EAlign::Start, false);
      TextIn(Surface, FSlateRect(WhoLeft, Cells.Top, WhoLeft + MomentWho, Cells.Bottom), *Moment.Who, FInk(SmallWho, Style.CInk));
      TextIn(Surface, FSlateRect(WhoLeft + MomentWho + CellGap, Cells.Top, Cells.Right - HitWidth - CellGap, Cells.Bottom), *Moment.With, FInk(SmallText, Style.HudInkSoft));
      TextIn(Surface, Cells, *Moment.Amount, FInk(SmallMono, Moment.Ink), EAlign::End, false);
      Y += MomentHeight;
    }
  }

  virtual void OnClick() override {
    const FSlateRect Dialog(0.f, 0.f, Box.Right - Box.Left, Box.Bottom - Box.Top);
    if (bDismissed) {
      if (Pointer.Clicked(Dialog)) bDismissed = false;
    } else if (Pointer.Clicked(CyberlaneHudDialog::CloseBox(*Context, Inside()))) {
      // Dismissed on the interface's side: the view goes on showing the recap, so that the button can bring it back.
      bDismissed = true;
    }
  }

  virtual void OnWheel(float Notches) override { Scroll -= Notches * WheelStep; }

  FCyberlaneHudText Title, Total;
  TArray<FString> TitleLines;
  TArray<FGroup> Groups;
  TArray<FMoment> Moments;
  cl::view::Team Team = cl::view::Team::A;
  double SeenAt = -1.0;
  float LaidWidth = 0.f, GroupHeight = 0.f, MomentHeight = 0.f, BodyHeight = 0.f, ViewHeight = 0.f, Scroll = 0.f;
  bool bDismissed = false;
};

bool Shown(const cl::view::Frame& Frame) {
  return Frame.screen == cl::view::Screen::Match && Frame.hud.recap.shown;
}

}  // namespace DeathRecap

CYBERLANE_REGISTER(Screen, DeathRecap) {
  Registry.Add(TEXT("DeathRecap"), CyberlaneHud::Entry<DeathRecap::SElement>(13, &DeathRecap::Shown));
}
