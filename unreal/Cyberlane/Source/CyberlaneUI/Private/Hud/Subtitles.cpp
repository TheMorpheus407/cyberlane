// Captions of the announcer and of figures' voices. Design: docs/unreal/modules/ui/hud.md, section Subtitles.cpp.
// Browser reference: audio/cuesView.ts:47-54, audio/sound.css:7-56, ui/hud-transients.css:51-59, 78-83. Which
// captions show, their wording and their life are the view's (Hud::subtitles, at most two); the scale is
// Hud::subtitleScale. In a match they stand in the lower stack over the action bar, on the result screen at the
// bottom left with the speaker above the text.
#include "Common/UiBrushes.h"
#include "HudDialog.h"
#include "HudElement.h"
#include "TransientLayout.h"

namespace Subtitles {

using namespace CyberlaneHudPaint;

// sound.css:8-56, plain pixels x the scale k where said. The colours are the sound sheet's own (no token).
constexpr int32 MostCaptions = 2;
constexpr float ColumnGap = 5.f;
constexpr float PartGap = 8.f;
constexpr float ResultPartGap = 4.f;   // --s-1: speaker above text on the result screen
constexpr float PadX = 12.f, PadY = 5.f;  // x k
constexpr float TextSize = 13.5f;         // x k
constexpr float LineHeight = 1.28f;
constexpr float Tracking = 0.01f;
constexpr float SpeakerSize = 0.78f;      // em
constexpr float SpeakerTracking = 0.08f;
constexpr float Radius = 6.f;
/** The text is at most this many characters wide ("31ch": the width of the digit zero). */
constexpr int32 TextColumns = 31;
/** A line's baseline lies about this share of the font size under its middle (Inter). */
constexpr float BaselineUnderMiddle = 0.35f;
const FLinearColor Fill_ = FLinearColor(FColor(10, 14, 24)).CopyWithNewOpacity(0.86f);
const FLinearColor VoiceLine = FLinearColor(FColor(130, 180, 255)).CopyWithNewOpacity(0.28f);
const FLinearColor AnnouncerLine = FLinearColor(FColor(106, 212, 255)).CopyWithNewOpacity(0.55f);
const FLinearColor TextInk = FLinearColor(FColor(0xf3, 0xf7, 0xff));
const FLinearColor AnnouncerSpeaker = FLinearColor(FColor(0x79, 0xd8, 0xff));
const FLinearColor VoiceSpeaker = FLinearColor(FColor(0xff, 0xd1, 0x80));
const FCyberlaneUiShadow Shadow = {FVector2D(0.0, 4.0), 16.f, FLinearColor(0.f, 0.f, 0.f, 0.45f)};


struct FCaption {
  FCyberlaneHudText Speaker, Text;
  TArray<FString> Lines;
  float SpeakerWidth = 0.f;
  float TextWidth = 0.f;
  /** What the lines were broken for: they are broken anew when one of these changes. */
  float BrokenAt = 0.f;
  bool bAnnouncer = false;
  FVector2D Size = FVector2D::ZeroVector;
};

/** Breaks the text into lines no wider than Limit (the dialogs' wrap) and returns the widest line's width. */
float Break(const FString& Text, const FSlateFontInfo& Font, float Limit, float PixelScale, TArray<FString>& Lines) {
  CyberlaneHudDialog::Wrap(Font, Text, Limit, PixelScale, Lines);
  float Widest = 0.f;
  for (const FString& Line : Lines) Widest = FMath::Max(Widest, static_cast<float>(Measure(Font, Line, PixelScale).X));
  return Widest;
}

bool Shown(const cl::view::Frame& Frame) {
  return Frame.screen == cl::view::Screen::Match || Frame.screen == cl::view::Screen::Result;
}

class SElement final : public SCyberlaneHudElement {
public:
  virtual void Take(const FCyberlaneUiContext& InContext) override {
    const cl::view::Hud& Hud = InContext.Frame->hud;
    const FCyberlaneUiStyle& Style = *InContext.Style;
    const FCyberlaneUiScale& Scale = InContext.Scale;
    FCyberlaneTransientLayout& Layout = FCyberlaneTransientLayout::Of(InContext);
    K = FMath::Clamp(Hud.subtitleScale, 1.f, 2.f);
    bStacked = Layout.Surface() == ECyberlaneTransientSurface::Result;
    // In a match never wider than the room between the own panel and its mirror (hud-transients.css:51-54).
    float Limit = Layout.MaxWidth(InContext, ECyberlaneTransient::Captions);
    if (!bStacked) Limit = FMath::Min(Limit, Scale.Vw(100.f) - 2.f * (Scale.Edge + Style.HudOperativeUnits * Scale.Unit + Style.TransientGap));
    const FSlateFontInfo TextFont = Style.Text(TextSize * K, 400, Tracking);
    const FSlateFontInfo SpeakerFont = Style.Text(TextSize * K * SpeakerSize, 700, SpeakerTracking);
    const float Columns = Measure(TextFont, TEXT("0"), PaintedScale()).X * TextColumns;
    Count = FMath::Min(static_cast<int32>(Hud.subtitles.size()), MostCaptions);
    FVector2D Whole = FVector2D::ZeroVector;
    for (int32 Index = 0; Index < Count; ++Index) {
      const cl::view::Subtitle& Model = Hud.subtitles[Index];
      FCaption& Caption = Captions[Index];
      Caption.bAnnouncer = Model.announcer;
      const bool bSpeaker = Caption.Speaker.Set(Model.speaker, true);
      const bool bText = Caption.Text.Set(Model.text);
      const float Inner = FMath::Max(0.f, Limit - (PadX * K + 1.f) * 2.f);
      if (bSpeaker || Caption.BrokenAt == 0.f) Caption.SpeakerWidth = Measure(SpeakerFont, *Caption.Speaker, PaintedScale()).X;
      const float Lead = bStacked || Caption.Speaker.IsEmpty() ? 0.f : Caption.SpeakerWidth + PartGap;
      const float Room = FMath::Max(1.f, FMath::Min(Columns, Inner - Lead));
      const float Key = Room + K * 1000.f + (bStacked ? 0.5f : 0.f);
      if (bText || bSpeaker || Caption.BrokenAt != Key) {
        Caption.BrokenAt = Key;
        Caption.TextWidth = Break(*Caption.Text, TextFont, Room, PaintedScale(), Caption.Lines);
      }
      const float LineStep = TextSize * K * LineHeight;
      if (bStacked) {
        const float SpeakerLine = Caption.Speaker.IsEmpty() ? 0.f : TextSize * K * SpeakerSize * LineHeight + ResultPartGap;
        Caption.Size = FVector2D(FMath::Max(Caption.SpeakerWidth, Caption.TextWidth), SpeakerLine + Caption.Lines.Num() * LineStep);
      } else {
        Caption.Size = FVector2D(Lead + Caption.TextWidth, FMath::Max(1, Caption.Lines.Num()) * LineStep);
      }
      Caption.Size += FVector2D((PadX * K + 1.f) * 2.f, (PadY * K + 1.f) * 2.f);
      Whole.X = FMath::Max(Whole.X, Caption.Size.X);
      Whole.Y += Caption.Size.Y + (Index > 0 ? ColumnGap : 0.f);
    }
    const FCyberlaneTransientBox Place = Layout.Report(InContext, ECyberlaneTransient::Captions, Count > 0, Whole);
    Box = Place.bShown ? Place.Box : FSlateRect(0.f, 0.f, 0.f, 0.f);
  }

private:
  virtual void Draw(const FSurface& Canvas) const override {
    const FCyberlaneUiStyle& Style = Canvas.Style();
    const float Width = Box.Right - Box.Left;
    const FSlateFontInfo TextFont = Style.Text(TextSize * K, 400, Tracking);
    const FSlateFontInfo SpeakerFont = Style.Text(TextSize * K * SpeakerSize, 700, SpeakerTracking);
    const float LineStep = TextSize * K * LineHeight;
    const int32 Base = Canvas.Layer;
    float Top = 0.f;
    for (int32 Index = 0; Index < Count; ++Index) {
      const FCaption& Caption = Captions[Index];
      const float W = FMath::Min(static_cast<float>(Caption.Size.X), Width);
      const FSlateRect Chip((Width - W) * 0.5f, Top, (Width + W) * 0.5f, Top + Caption.Size.Y);
      Canvas.Layer = Base;
      const FGeometry Child = Canvas.Geometry.MakeChild(FVector2f(W, Caption.Size.Y), FSlateLayoutTransform(FVector2f(Chip.Left, Chip.Top)));
      CyberlaneUiBrushes::Shadow({Canvas.Out, Canvas.Layer, Child, Canvas.Opacity}, Shadow);
      Canvas.Lift();
      Rounded(Canvas, Chip, Radius, Fill_, Caption.bAnnouncer ? AnnouncerLine : VoiceLine);
      Canvas.Lift();
      const FInk SpeakerInk(SpeakerFont, Caption.bAnnouncer ? AnnouncerSpeaker : VoiceSpeaker);
      const FInk TextInk_(TextFont, TextInk);
      float X = Chip.Left + 1.f + PadX * K;
      float Y = Chip.Top + 1.f + PadY * K;
      if (!Caption.Speaker.IsEmpty()) {
        if (bStacked) {
          const float SpeakerLine = TextSize * K * SpeakerSize * LineHeight;
          Text(Canvas, FVector2D(X, Y + SpeakerLine * 0.5f), *Caption.Speaker, SpeakerInk, EAlign::Start, EAlign::Centre);
          Y += SpeakerLine + ResultPartGap;
        } else {
          // On the first line's baseline: the smaller face's middle lies lower than the text's.
          const float Lower = BaselineUnderMiddle * TextSize * K * (1.f - SpeakerSize);
          Text(Canvas, FVector2D(X, Y + LineStep * 0.5f + Lower), *Caption.Speaker, SpeakerInk, EAlign::Start, EAlign::Centre);
          X += Caption.SpeakerWidth + PartGap;
        }
      }
      for (const FString& Line : Caption.Lines) {
        Text(Canvas, FVector2D(X, Y + LineStep * 0.5f), Line, TextInk_, EAlign::Start, EAlign::Centre);
        Y += LineStep;
      }
      Top += Caption.Size.Y + ColumnGap;
    }
    Canvas.Layer = Base + 2;
  }

  FCaption Captions[MostCaptions];
  int32 Count = 0;
  float K = 1.f;
  bool bStacked = false;
};

}  // namespace Subtitles

CYBERLANE_REGISTER(Screen, Subtitles) {
  // One screen has one layer: the result stack's 31, over the result (30). In a match that is above the lower stack's
  // 12, which changes nothing: whatever lies between (dialogs, the shop) makes the surface modal and hides captions.
  Registry.Add(TEXT("Subtitles"), CyberlaneHud::Entry<Subtitles::SElement>(31, &Subtitles::Shown));
}
