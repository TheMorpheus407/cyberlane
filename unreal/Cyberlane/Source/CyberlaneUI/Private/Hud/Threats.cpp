// What the sound says, for eyes: the persistent threat pills under the strip and the short edge cues at the top,
// bottom, left and right. Design: docs/unreal/modules/ui/hud.md, section Threats.cpp. Browser reference:
// audio/cuesView.ts:11-62, audio/sound.css:58-119, game/hud/transientLayoutView.ts:63-76. Which pills and cues exist,
// their order, side and life are the view's (Hud::threats, Hud::edgeCues); the setting that switches them off empties
// both lists there.
//
// One element for five rows of the transient layout (the pills and the cues of each side): each row reports its
// size and is drawn in the box it gets.
#include "Common/UiBrushes.h"
#include "HudElement.h"
#include "TransientLayout.h"

namespace Threats {

using namespace CyberlaneHudPaint;

// sound.css:59-119, plain pixels. The colours have no token: they are the browser's sound sheet's own.
constexpr float TextSize = 11.f;
constexpr float PillTracking = 0.1f, CueTracking = 0.08f;
constexpr float PadX = 10.f, PadY = 4.f;
constexpr float Radius = 4.f;
constexpr float PillGap = 8.f, CueGap = 4.f;
constexpr float BodyLine = 1.4f;
const FLinearColor PillFill = FLinearColor(FColor(14, 10, 18)).CopyWithNewOpacity(0.88f);
const FLinearColor PillDanger = FLinearColor(FColor(0xff, 0x6b, 0x7a));
const FLinearColor PillWarn = FLinearColor(FColor(0xff, 0xc8, 0x61));
const FLinearColor CueFill = FLinearColor(FColor(12, 16, 28)).CopyWithNewOpacity(0.85f);
const FLinearColor CueDangerInk = FLinearColor(FColor(0xff, 0x80, 0x90)), CueDangerLine = FLinearColor(FColor(255, 95, 118)).CopyWithNewOpacity(0.8f);
const FLinearColor CueWarnInk = FLinearColor(FColor(0xff, 0xd0, 0x7a)), CueWarnLine = FLinearColor(FColor(255, 200, 97)).CopyWithNewOpacity(0.8f);
const FLinearColor CueObjectiveInk = FLinearColor(FColor(0x8e, 0xe0, 0xff)), CueObjectiveLine = FLinearColor(FColor(105, 212, 255)).CopyWithNewOpacity(0.8f);
const FCyberlaneUiShadow PillShadow = {FVector2D(0.0, 2.0), 10.f, FLinearColor(0.f, 0.f, 0.f, 0.45f)};
/** The edge cue the pill "STRUCTURE LOCK" already says for the whole lock (transientLayoutView.ts:68-72). */
constexpr cl::view::Text LockReceipt = "TOWER LOCK";

struct FMark {
  FCyberlaneHudText Label;
  FLinearColor Ink, Line;
  float Width = 0.f;
  /** Its box inside its row, set when the row is laid out. */
  FSlateRect Box = FSlateRect(0.f, 0.f, 0.f, 0.f);
};

/** A wrapping, centred row of marks: one item of the transient layout. */
struct FRow {
  ECyberlaneTransient Item;
  bool bPills;
  TArray<FMark> Marks;
  int32 Count = 0;
  FSlateRect Place = FSlateRect(0.f, 0.f, 0.f, 0.f);
  bool bShown = false;
};

class SElement final : public SCyberlaneHudElement {
public:
  virtual void Take(const FCyberlaneUiContext& InContext) override {
    const cl::view::Hud& Hud = InContext.Frame->hud;
    TakeViewport(InContext);
    for (FRow& Row : Rows) Row.Count = 0;
    const FCyberlaneUiStyle& Style = *InContext.Style;
    for (const cl::view::ThreatBadge& Badge : Hud.threats) {
      const bool bWarn = Badge.kind == cl::view::ThreatKind::CoreExposed;
      Add(Rows[0], Badge.text, bWarn ? PillWarn : PillDanger, bWarn ? PillWarn : PillDanger, Style.Text(TextSize, 700, PillTracking));
    }
    for (const cl::view::EdgeCue& Cue : Hud.edgeCues) {
      if (Cue.label == LockReceipt) continue;
      FRow& Row = Rows[1 + static_cast<int32>(Cue.side)];
      const bool bDanger = Cue.severity == cl::view::EdgeCue::Severity::Danger, bWarn = Cue.severity == cl::view::EdgeCue::Severity::Warn;
      Add(Row, Cue.label, bDanger ? CueDangerInk : bWarn ? CueWarnInk : CueObjectiveInk, bDanger ? CueDangerLine : bWarn ? CueWarnLine : CueObjectiveLine,
          Style.Text(TextSize, 700, CueTracking));
    }
    FCyberlaneTransientLayout& Layout = FCyberlaneTransientLayout::Of(InContext);
    for (FRow& Row : Rows) {
      const FVector2D Size = Wrap(Row, Layout.MaxWidth(InContext, Row.Item));
      const FCyberlaneTransientBox Got = Layout.Report(InContext, Row.Item, Row.Count > 0, Size);
      Row.bShown = Got.bShown;
      Row.Place = Got.Box;
    }
  }

private:
  void Add(FRow& Row, cl::view::Text Label, const FLinearColor& Ink, const FLinearColor& Line, const FSlateFontInfo& Font) {
    if (Row.Count == Row.Marks.Num()) Row.Marks.AddDefaulted();
    FMark& Mark = Row.Marks[Row.Count++];
    if (Mark.Label.Set(Label, true) || Mark.Width <= 0.f) Mark.Width = Measure(Font, *Mark.Label, PaintedScale()).X + (PadX + 1.f) * 2.f;
    Mark.Ink = Ink;
    Mark.Line = Line;
  }

  /** Lays the row's marks out in centred lines no wider than Limit; returns the row's size. */
  static FVector2D Wrap(FRow& Row, float Limit) {
    const float Gap = Row.bPills ? PillGap : CueGap;
    const float Height = TextSize * BodyLine + (PadY + 1.f) * 2.f;
    float Widest = 0.f, Top = 0.f;
    for (int32 First = 0; First < Row.Count;) {
      float Width = 0.f;
      int32 End = First;
      while (End < Row.Count && (End == First || Width + Gap + Row.Marks[End].Width <= Limit)) {
        Width += (End == First ? 0.f : Gap) + FMath::Min(Row.Marks[End].Width, Limit);
        ++End;
      }
      // X is set against the line's own left; Draw centres the line in the row's box.
      float X = -Width * 0.5f;
      for (int32 Index = First; Index < End; ++Index) {
        const float W = FMath::Min(Row.Marks[Index].Width, Limit);
        Row.Marks[Index].Box = FSlateRect(X, Top, X + W, Top + Height);
        X += W + Gap;
      }
      Widest = FMath::Max(Widest, Width);
      Top += Height + Gap;
      First = End;
    }
    return FVector2D(Widest, Row.Count > 0 ? Top - Gap : 0.f);
  }

  virtual void Draw(const FSurface& Canvas) const override {
    const FCyberlaneUiStyle& Style = Canvas.Style();
    const int32 Base = Canvas.Layer;
    for (const FRow& Row : Rows) {
      if (!Row.bShown) continue;
      const FVector2D Origin((Row.Place.Left + Row.Place.Right) * 0.5, Row.Place.Top);
      const FSlateFontInfo Font = Style.Text(TextSize, 700, Row.bPills ? PillTracking : CueTracking);
      for (int32 Index = 0; Index < Row.Count; ++Index) {
        const FMark& Mark = Row.Marks[Index];
        const FSlateRect At = Mark.Box.OffsetBy(FVector2f(Origin));
        Canvas.Layer = Base;
        if (Row.bPills) {
          const FGeometry Child = Canvas.Geometry.MakeChild(FVector2f(At.Right - At.Left, At.Bottom - At.Top), FSlateLayoutTransform(FVector2f(At.Left, At.Top)));
          CyberlaneUiBrushes::Shadow({Canvas.Out, Canvas.Layer, Child, Canvas.Opacity}, PillShadow);
        }
        Canvas.Lift();
        Rounded(Canvas, At, Radius, Row.bPills ? PillFill : CueFill, Mark.Line);
        Canvas.Lift();
        TextIn(Canvas, At.InsetBy(FMargin(PadX + 1.f, 0.f)), *Mark.Label, FInk(Font, Mark.Ink), EAlign::Centre);
      }
    }
    Canvas.Layer = Base + 2;
  }

  FRow Rows[5] = {{ECyberlaneTransient::Threats, true},
                  {ECyberlaneTransient::UpperCues, false},
                  {ECyberlaneTransient::LowerCues, false},
                  {ECyberlaneTransient::LeftCues, false},
                  {ECyberlaneTransient::RightCues, false}};
};

}  // namespace Threats

CYBERLANE_REGISTER(Screen, Threats) {
  Registry.Add(TEXT("Threats"), CyberlaneHud::Entry<Threats::SElement>(11, &CyberlaneHud::InMatch));
}
