// The automation level's badge (LevelBadge.h). Design: docs/unreal/modules/ui/menus.md, section 0.2 ("Level badge").
// Browser reference: scripts/scripts.css:6-10.
#include "LevelBadge.h"

#include "Common/UiBrushes.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Text/STextBlock.h"

namespace LevelBadge {

constexpr float Height = 18.f, PaddingSide = 6.f, Border = 1.f;
constexpr float TextPx = 11.f, Tracking = 0.04f;
constexpr int32 Weight = 700;

/** The border's and the text's colour of a level. */
struct FLook {
  FLinearColor Line, Ink;
};

FLook LookOf(const FCyberlaneUiStyle& Style, cl::view::Text LevelId) {
  if (LevelId == "human") return {Style.CInk3, Style.CInk2};
  if (LevelId == "base") return {Style.CBw, Style.CTech};
  if (LevelId == "noMovement") return {Style.CWarn, Style.CWarn};
  if (LevelId == "full") return {Style.CEn, Style.COverride};
  // The badge's own rule, without a level.
  return {Style.CLineStrong, Style.CInk2};
}

}  // namespace LevelBadge

void CyberlaneMenu::SCyberlaneLevelBadge::Construct(const FArguments& InArgs) {
  Context = InArgs._Context;
  const FCyberlaneUiStyle& Style = *Context->Style;
  const LevelBadge::FLook Look = LevelBadge::LookOf(Style, {});
  Line = Look.Line;
  SetVisibility(EVisibility::HitTestInvisible);
  ChildSlot[
    // The box's height includes its border; the label is centred in it.
    SNew(SBox).HeightOverride(LevelBadge::Height).Padding(FMargin(LevelBadge::Border + LevelBadge::PaddingSide, 0.f)).VAlign(VAlign_Center)[
      SAssignNew(Label, STextBlock).Font(Style.Text(LevelBadge::TextPx, LevelBadge::Weight, LevelBadge::Tracking)).ColorAndOpacity(Look.Ink)
    ]
  ];
}

void CyberlaneMenu::SCyberlaneLevelBadge::SetLevel(cl::view::Text InLabel, cl::view::Text InLevelId) {
  if (LabelKept.Set(InLabel)) Label->SetText(LabelKept.Get());
  if (LevelId != InLevelId) {
    LevelId.assign(InLevelId);
    const LevelBadge::FLook Look = LevelBadge::LookOf(*Context->Style, InLevelId);
    Line = Look.Line;
    Label->SetColorAndOpacity(Look.Ink);
    Invalidate(EInvalidateWidgetReason::Paint);
  }
}

int32 CyberlaneMenu::SCyberlaneLevelBadge::OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
                                                   FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle,
                                                   bool bParentEnabled) const {
  LayerId = CyberlaneUiBrushes::Outline({OutDrawElements, LayerId, AllottedGeometry, InWidgetStyle.GetColorAndOpacityTint().A}, LevelBadge::Border, Line);
  return SCompoundWidget::OnPaint(Args, AllottedGeometry, MyCullingRect, OutDrawElements, LayerId + 1, InWidgetStyle, bParentEnabled);
}
