// The announcement under the top strip: structures down or back, Cores open, objectives. Design:
// docs/unreal/modules/ui/hud.md, section Banner.cpp. Browser reference: game/hud/feedback.ts:17-21, 49-67,
// ui/hud.css:205-213. Which banner shows and for how long is the view's (Hud::banner).
#include "TransientLine.h"

namespace Banner {

// hud.css:205-213: padding 6 px 12 px, weight 750, the flag 13 px with 7 px to the text.
constexpr FCyberlaneTransientLineLook Look = {12.f, 6.f, 750, FCyberlaneTransientLineLook::ESide::Bottom, TEXT("flag"), 13.f, 7.f};

class SElement final : public SCyberlaneHudElement {
public:
  virtual void Take(const FCyberlaneUiContext& InContext) override {
    const cl::view::Frame& Frame = *InContext.Frame;
    const cl::view::Banner& Model = Frame.hud.banner;
    Team = CyberlaneHudPaint::RelationTeam(Model.relation, Frame.self.team);
    Box = Line.Take(InContext, ECyberlaneTransient::Banner, Model.shown ? Model.text : cl::view::Text(), PaintedScale());
  }

private:
  virtual void Draw(const CyberlaneHudPaint::FSurface& Canvas) const override {
    const FCyberlaneUiStyle& Style = Canvas.Style();
    const bool bTeam = Team != cl::view::Team::Neutral;
    Line.Draw(Canvas, Style.CInk, bTeam ? Style.TeamColour(Team) : Style.HudBorder, bTeam ? Style.TeamColour(Team) : Style.CAccent);
  }

  FCyberlaneTransientLine Line{Look};
  cl::view::Team Team = cl::view::Team::Neutral;
};

}  // namespace Banner

CYBERLANE_REGISTER(Screen, Banner) {
  Registry.Add(TEXT("Banner"), CyberlaneHud::Entry<Banner::SElement>(11, &CyberlaneHud::InMatch));
}
