// The short message over the action bar: a refusal, a hint. Design: docs/unreal/modules/ui/hud.md, section Toast.cpp.
// Browser reference: game/hud/feedback.ts:22-47, ui/hud-programs.css:75-78. Which message shows and for how long is
// the view's (Hud::toast); a bad toast has no look of its own (hud.md, Not determinable).
#include "TransientLine.h"

namespace Toast {

// hud-programs.css:75-78: padding 5 px 11 px, weight 650, the left border in the accent.
constexpr FCyberlaneTransientLineLook Look = {11.f, 5.f, 650, FCyberlaneTransientLineLook::ESide::Left};

class SElement final : public SCyberlaneHudElement {
public:
  virtual void Take(const FCyberlaneUiContext& InContext) override {
    const cl::view::Toast& Model = InContext.Frame->hud.toast;
    Box = Line.Take(InContext, ECyberlaneTransient::Toast, Model.shown ? Model.text : cl::view::Text(), PaintedScale());
  }

private:
  virtual void Draw(const CyberlaneHudPaint::FSurface& Canvas) const override {
    Line.Draw(Canvas, Canvas.Style().CInk, Canvas.Style().CAccent, Canvas.Style().CAccent);
  }

  FCyberlaneTransientLine Line{Look};
};

}  // namespace Toast

CYBERLANE_REGISTER(Screen, Toast) {
  Registry.Add(TEXT("Toast"), CyberlaneHud::Entry<Toast::SElement>(12, &CyberlaneHud::InMatch));
}
