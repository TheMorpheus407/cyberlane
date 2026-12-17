// The card of the Program under the pointer: name, summary, key figures, generated lines, and the Uplink's note.
// Part of the action bar; it stands in the "details" band of the lower transient stack. Design:
// docs/unreal/modules/ui/hud.md, section ProgramTip.cpp. Browser reference: game/hud/programTip.ts,
// game/hud/programBar.ts:197-211, style.css:32-41, ui/hud-programs.css:71-74. The card's texts are the view's
// (ProgramSlot::tip); the slot is the one the bar reports as hovered.
#include "ActionBar.h"
#include "HudDialog.h"
#include "HudElement.h"
#include "TransientLayout.h"

namespace ProgramTip {

using namespace CyberlaneHudPaint;

// style.css:33-41, plain pixels.
constexpr float WidthMax = 360.f, WidthVw = 42.f;
constexpr float SmallSize = 11.f;
constexpr float BodyLine = 1.4f;
constexpr float SummaryAbove = 3.f;
constexpr float FactRowGap = 1.f;
constexpr float DepthIndent = 12.f;
constexpr float NoteRule = 1.f;
/** The Uplink's slot index (intents.h). */
constexpr int32 UplinkSlot = 24;

enum class EFace : uint8 { Name, Summary, Label, Value, Line, Note };

/** One laid-out line of the card. */
struct FRun {
  FString Text;
  EFace Face;
  FVector2D At;
};

class SElement final : public SCyberlaneHudElement {
public:
  virtual void Take(const FCyberlaneUiContext& InContext) override {
    const cl::view::Frame& Frame = *InContext.Frame;
    FCyberlaneTransientLayout& Layout = FCyberlaneTransientLayout::Of(InContext);
    const int32 Hovered = CyberlaneActionBar::HoveredSlot();
    const cl::view::ProgramSlot* Slot = nullptr;
    if (Hovered >= 0) {
      for (const cl::view::ProgramSlot& Candidate : Frame.self.programs) {
        if (!Candidate.id.empty() && (Candidate.uplink ? Hovered == UplinkSlot : Candidate.slot == Hovered)) Slot = &Candidate;
      }
    }
    const float Width = FMath::Min(WidthMax, InContext.Scale.Vw(WidthVw));
    if (Slot) {
      const cl::view::ProgramTip& Tip = Slot->tip;
      bool bChanged = Name.Set(Tip.name.empty() ? Slot->name : Tip.name);
      bChanged |= Summary.Set(Tip.summary);
      bChanged |= Note.Set(Tip.note);
      bChanged |= Facts.Num() != static_cast<int32>(Tip.facts.size()) * 2 || Lines.Num() != static_cast<int32>(Tip.lines.size());
      Facts.SetNum(static_cast<int32>(Tip.facts.size()) * 2, EAllowShrinking::No);
      Lines.SetNum(static_cast<int32>(Tip.lines.size()), EAllowShrinking::No);
      Depths.SetNum(Lines.Num(), EAllowShrinking::No);
      for (int32 Index = 0; Index < static_cast<int32>(Tip.facts.size()); ++Index) {
        bChanged |= Facts[Index * 2].Set(Tip.facts[Index].label);
        bChanged |= Facts[Index * 2 + 1].Set(Tip.facts[Index].value);
      }
      for (int32 Index = 0; Index < Lines.Num(); ++Index) {
        bChanged |= Lines[Index].Set(Tip.lines[Index].text);
        bChanged |= Depths[Index] != Tip.lines[Index].depth;
        Depths[Index] = Tip.lines[Index].depth;
      }
      if (bChanged || LaidOutFor != Width * PaintedScale()) {
        LaidOutFor = Width * PaintedScale();
        LayOut(InContext, Width);
      }
    }
    const FCyberlaneTransientBox Place = Layout.Report(InContext, ECyberlaneTransient::ProgramTip, Slot != nullptr, FVector2D(Width, Height));
    Box = Place.bShown && Slot ? Place.Box : FSlateRect(0.f, 0.f, 0.f, 0.f);
  }

private:
  FSlateFontInfo FontOf(const FCyberlaneUiStyle& Style, EFace Face) const {
    switch (Face) {
      case EFace::Name: return Style.Text(Style.TBody, 800);
      case EFace::Label:
      case EFace::Note: return Style.Text(SmallSize);
      case EFace::Summary:
      case EFace::Value:
      case EFace::Line: break;
    }
    return Style.Text(Style.TSmall);
  }

  /** Breaks every text to the card's width and stands the lines under each other. */
  void LayOut(const FCyberlaneUiContext& InContext, float Width) {
    const FCyberlaneUiStyle& Style = *InContext.Style;
    const float Pixels = PaintedScale();
    const float Pad = Style.S3 + 1.f;
    const float Inner = Width - Pad * 2.f;
    Runs.Reset();
    float Y = Pad;
    TArray<FString> Broken;
    auto Paragraph = [&](const FString& Text, EFace Face, float X, float Room, float LineHeight) {
      CyberlaneHudDialog::Wrap(FontOf(Style, Face), Text, Room, Pixels, Broken);
      float Used = 0.f;
      for (FString& Line : Broken) {
        Runs.Add({MoveTemp(Line), Face, FVector2D(X, Y + Used + LineHeight * 0.5f)});
        Used += LineHeight;
      }
      return Used;
    };
    const float SmallLine = Style.TSmall * BodyLine;
    Y += Paragraph(*Name, EFace::Name, Pad, Inner, Style.TBody * BodyLine);
    if (!Summary.IsEmpty()) Y += SummaryAbove + Paragraph(*Summary, EFace::Summary, Pad, Inner, SmallLine);
    Y += Style.S2;
    if (!Facts.IsEmpty()) {
      // Two columns: the labels as wide as the widest, the values in the rest.
      float LabelWidth = 0.f;
      for (int32 Index = 0; Index < Facts.Num(); Index += 2)
        LabelWidth = FMath::Max(LabelWidth, static_cast<float>(Measure(FontOf(Style, EFace::Label), *Facts[Index], Pixels).X));
      LabelWidth = FMath::Min(LabelWidth, Inner * 0.5f);
      const float ValueX = Pad + LabelWidth + Style.S3;
      for (int32 Index = 0; Index < Facts.Num(); Index += 2) {
        const float LabelRows = Paragraph(*Facts[Index], EFace::Label, Pad, LabelWidth + 0.5f, SmallLine);
        const float ValueRows = Paragraph(*Facts[Index + 1], EFace::Value, ValueX, Width - Pad - ValueX, SmallLine);
        Y += FMath::Max(LabelRows, ValueRows) + FactRowGap;
      }
      Y += Style.S2 - FactRowGap;
    }
    for (int32 Index = 0; Index < Lines.Num(); ++Index) {
      const float Indent = Depths[Index] * DepthIndent;
      Y += Paragraph(*Lines[Index], EFace::Line, Pad + Indent, FMath::Max(DepthIndent, Inner - Indent), SmallLine);
    }
    RuleAt = -1.f;
    if (!Note.IsEmpty()) {
      Y += Style.S2;
      RuleAt = Y;
      Y += NoteRule + Style.S1;
      Y += Paragraph(*Note, EFace::Note, Pad, Inner, SmallSize * BodyLine);
    }
    Height = Y + Pad;
  }

  virtual void Draw(const FSurface& Canvas) const override {
    const FCyberlaneUiStyle& Style = Canvas.Style();
    const float Width = Box.Right - Box.Left;
    Frame(Canvas, FSlateRect(0.f, 0.f, Width, Box.Bottom - Box.Top));
    if (RuleAt >= 0.f) Fill(Canvas, FSlateRect(Style.S3 + 1.f, RuleAt, Width - Style.S3 - 1.f, RuleAt + Canvas.Hair(NoteRule)), Style.CLine);
    Canvas.Lift();
    for (const FRun& Run : Runs) {
      const FLinearColor Colour = Run.Face == EFace::Label || Run.Face == EFace::Note ? Style.CInk3 : Run.Face == EFace::Line ? Style.CInk2 : Style.CInk;
      Text(Canvas, Run.At, Run.Text, FInk(FontOf(Style, Run.Face), Colour), EAlign::Start, EAlign::Centre);
    }
  }

  FCyberlaneHudText Name, Summary, Note;
  /** Label and value by turns. */
  TArray<FCyberlaneHudText> Facts;
  TArray<FCyberlaneHudText> Lines;
  TArray<int32> Depths;
  TArray<FRun> Runs;
  float Height = 0.f;
  float RuleAt = -1.f;
  float LaidOutFor = 0.f;
};

}  // namespace ProgramTip

CYBERLANE_REGISTER(Screen, ProgramTip) {
  Registry.Add(TEXT("ProgramTip"), CyberlaneHud::Entry<ProgramTip::SElement>(12, &CyberlaneHud::InMatch));
}
