// The texts the player's own script draws: on the map or at three fixed places of the screen. Design:
// docs/unreal/modules/ui/hud.md, section ScriptTexts.cpp. Browser reference: game/scriptOverlayView.ts,
// ui/hud-scripts.css:39-52.
#include "HudElement.h"

namespace ScriptTexts {

using namespace CyberlaneHudPaint;
using EAnchor = cl::view::ScriptText::Anchor;

// hud-scripts.css:39-52.
constexpr float Tracking = 0.08f;
constexpr float LineHeight = 1.2f;
constexpr float Opacity = 0.88f;
constexpr float ColumnGap = 4.f;
/** Where the three screen columns stand, as shares of the viewport's height: top and centre by their top, bottom by its bottom. */
constexpr float TopAt = 0.23f, CentreAt = 0.36f, BottomAt = 1.f - 0.26f;
/** The two black shadows ((0, 0) blur 2 and (0, 1) blur 3) as the kit draws shadows: an edge and a lowered copy. */
constexpr float EdgeOpacity = 0.6f, DropOpacity = 0.7f;
/** Among the world marks: under every other mark (layer 0, and first by name among the screens of that layer). */
constexpr int32 Layer = 0;

struct FLine {
  FCyberlaneHudText Text;
  EAnchor Anchor = EAnchor::Map;
  /** A text on the map: its centre on the viewport; hidden while that point is not visible. */
  FVector2D Centre = FVector2D::ZeroVector;
  bool bVisible = false;
  FLinearColor Colour = FLinearColor::White;
};

class SElement final : public SCyberlaneHudElement {
public:
  virtual void Take(const FCyberlaneUiContext& InContext) override {
    const cl::view::List<cl::view::ScriptText> Texts = InContext.Frame->hud.script.texts;
    Lines.SetNum(static_cast<int32>(Texts.size()), EAllowShrinking::No);
    for (int32 Index = 0; Index < Lines.Num(); ++Index) {
      const cl::view::ScriptText& From = Texts[Index];
      FLine& Line = Lines[Index];
      Line.Text.Set(From.text);
      Line.Anchor = From.anchor;
      Line.Colour = FLinearColor(FColor((From.rgb >> 16) & 0xff, (From.rgb >> 8) & 0xff, From.rgb & 0xff));
      Line.bVisible = From.anchor != EAnchor::Map || InContext.ScreenOf(From.pos.x, 0.0, From.pos.y, Line.Centre);
    }
    if (Lines.IsEmpty()) {
      Box = FSlateRect(0.f, 0.f, 0.f, 0.f);
    } else {
      TakeViewport(InContext);
    }
  }

private:
  virtual void Draw(const FSurface& Canvas) const override {
    const FCyberlaneUiStyle& Style = Canvas.Style();
    const FSurface Soft{Canvas.Out, Canvas.Layer, Canvas.Geometry, Canvas.Context, Canvas.Opacity * Opacity};
    FInk Ink(Style.Text(Style.TBody, 700, Tracking), FLinearColor::White);
    Ink.Edge = 1.f;
    Ink.EdgeColour = FLinearColor::Black.CopyWithNewOpacity(EdgeOpacity);
    Ink.Drop = FVector2D(0.0, 1.0);
    Ink.DropColour = FLinearColor::Black.CopyWithNewOpacity(DropOpacity);
    const float Width = Box.Right - Box.Left, Height = Box.Bottom - Box.Top;
    const float Pitch = Style.TBody * LineHeight + ColumnGap;
    int32 BottomCount = 0;
    for (const FLine& Line : Lines) BottomCount += Line.Anchor == EAnchor::Bottom ? 1 : 0;
    // Each column's next line: top and centre grow downward from their top, the bottom column ends at its bottom.
    float NextTop = Height * TopAt, NextCentre = Height * CentreAt;
    float NextBottom = Height * BottomAt - BottomCount * Pitch + ColumnGap;
    for (const FLine& Line : Lines) {
      if (!Line.bVisible || Line.Text.IsEmpty()) continue;
      Ink.Colour = Line.Colour;
      if (Line.Anchor == EAnchor::Map) {
        Text(Soft, Line.Centre, *Line.Text, Ink, EAlign::Centre, EAlign::Centre);
        continue;
      }
      float& Next = Line.Anchor == EAnchor::Top ? NextTop : Line.Anchor == EAnchor::Centre ? NextCentre : NextBottom;
      Text(Soft, FVector2D(Width * 0.5f, Next + Style.TBody * LineHeight * 0.5f), *Line.Text, Ink, EAlign::Centre, EAlign::Centre);
      Next += Pitch;
    }
  }

  TArray<FLine> Lines;
};

}  // namespace ScriptTexts

CYBERLANE_REGISTER(Screen, ScriptTexts) {
  Registry.Add(TEXT("ScriptTexts"), CyberlaneHud::Entry<ScriptTexts::SElement>(ScriptTexts::Layer, &CyberlaneHud::InMatch));
}
