// One line that says the mouse can be given to the match, while the match could hold it and does not. Design:
// docs/unreal/modules/ui/hud.md, section CaptureHint.cpp. Browser reference: game/input.ts:43-47, 155-159, 216-222,
// ui/hud.css:172-178, game/pointer.ts:36-64.
#include "Framework/Application/SlateApplication.h"
#include "HudElement.h"

namespace CaptureHint {

using namespace CyberlaneHudPaint;

/** Below the HUD's edge at the top, in plain pixels (hud.css:173). */
constexpr float TopOffset = 44.f;
constexpr float LineHeight = 1.4f;
constexpr cl::view::Text CaptureSetting = "mouseCapture";

/** What the frame alone decides; the interface's own states are asked in Take. */
bool Shown(const cl::view::Frame& Frame) {
  if (Frame.screen != cl::view::Screen::Match || Frame.shop.open || (Frame.self.aim.shown && Frame.self.aim.slot >= 0)) return false;
  for (const cl::view::Setting& Setting : Frame.settings.settings)
    if (Setting.id == CaptureSetting) return Setting.on;
  return false;
}

class SElement final : public SCyberlaneHudElement {
public:
  virtual void Take(const FCyberlaneUiContext& InContext) override {
    const FCyberlaneUiStyle& Style = *InContext.Style;
    // Shown while the game's window is the active one, the in-match menu is closed and the match does not hold the mouse.
    if (InContext.Open.bMenu || InContext.MouseHeld() || !FSlateApplication::IsInitialized() || !FSlateApplication::Get().IsActive()) {
      Box = FSlateRect(0.f, 0.f, 0.f, 0.f);
      return;
    }
    if (MeasuredAt != PaintedScale()) {
      MeasuredAt = PaintedScale();
      TextWidth = Measure(Style.Text(Style.TSmall), Line(), MeasuredAt).X;
    }
    const float Edge = InContext.Scale.Edge;
    Box = FSlateRect(Edge, Edge + TopOffset, Edge + TextWidth + (Style.S2 + 1.f) * 2.f, Edge + TopOffset + Style.TSmall * LineHeight + (Style.S1 + 1.f) * 2.f);
  }

private:
  static const FString& Line() {
    static const FString Text(TEXT("Click the field to capture the mouse"));
    return Text;
  }

  virtual void Draw(const FSurface& Canvas) const override {
    const FCyberlaneUiStyle& Style = Canvas.Style();
    const FSlateRect Whole(0.f, 0.f, Box.Right - Box.Left, Box.Bottom - Box.Top);
    Fill(Canvas, Whole, Style.CPanelGlass);
    Border(Canvas, Whole, Style.CLine);
    Canvas.Lift();
    TextIn(Canvas, Whole, Line(), FInk(Style.Text(Style.TSmall), Style.CInk2), EAlign::Centre, false);
  }

  float TextWidth = 0.f;
  float MeasuredAt = 0.f;
};

}  // namespace CaptureHint

CYBERLANE_REGISTER(Screen, CaptureHint) {
  Registry.Add(TEXT("CaptureHint"), CyberlaneHud::Entry<CaptureHint::SElement>(11, &CaptureHint::Shown));
}
