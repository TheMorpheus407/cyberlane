// The line that says who holds the Relay and what it pays; it shows only while no banner shows (the transient
// layout's precedence). Design: docs/unreal/modules/ui/hud.md, section RelayChip.cpp. Browser reference:
// game/hud.ts:82-83, 135-150, ui/hud.css:205-208.
#include "TransientLine.h"

namespace RelayChip {

// hud.css:205-208: padding 4 px 9 px, the bottom border in the holder's team colour.
constexpr FCyberlaneTransientLineLook Look = {9.f, 4.f, 400, FCyberlaneTransientLineLook::ESide::Bottom};

class SElement final : public SCyberlaneHudElement {
public:
  virtual void Take(const FCyberlaneUiContext& InContext) override {
    const cl::view::Frame& Frame = *InContext.Frame;
    Team = CyberlaneHudPaint::RelationTeam(Frame.hud.relayChipRelation, Frame.self.team);
    Box = Line.Take(InContext, ECyberlaneTransient::Relay, Frame.hud.relayChip, PaintedScale());
  }

private:
  virtual void Draw(const CyberlaneHudPaint::FSurface& Canvas) const override {
    const FCyberlaneUiStyle& Style = Canvas.Style();
    const FLinearColor Side = Team == cl::view::Team::Neutral ? Style.HudBorder : Style.TeamColour(Team);
    Line.Draw(Canvas, Style.HudInkSoft, Side, Side);
  }

  FCyberlaneTransientLine Line{Look};
  cl::view::Team Team = cl::view::Team::Neutral;
};

}  // namespace RelayChip

CYBERLANE_REGISTER(Screen, RelayChip) {
  Registry.Add(TEXT("RelayChip"), CyberlaneHud::Entry<RelayChip::SElement>(11, &CyberlaneHud::InMatch));
}
