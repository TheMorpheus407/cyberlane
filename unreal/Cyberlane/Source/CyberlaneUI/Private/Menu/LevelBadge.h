// The automation level's badge: the level's label in a bordered box, coloured by the level. Shown by the Scripts
// tile's summary line and by the room's setup.
// Design: docs/unreal/modules/ui/menus.md, section 0.2 ("Level badge"). Browser reference: scripts/scripts.css:6-10.
#pragma once

#include "CoreMinimal.h"
#include "CyberlaneUiContext.h"
#include "Widgets/DeclarativeSyntaxSupport.h"
#include "Widgets/SCompoundWidget.h"
#include "Common/UiText.h"

#include <string>

class STextBlock;

namespace CyberlaneMenu {

/**
 * One level badge: 18 px high, the label never wraps. It shows what it is told; the widget that holds it calls
 * SetLevel in its update (it compares, so every frame is fine) and decides whether the badge is seen.
 */
class SCyberlaneLevelBadge : public SCompoundWidget {
public:
  SLATE_BEGIN_ARGS(SCyberlaneLevelBadge) : _Context(nullptr) {}
  /** The interface's context (style); it outlives the widget. */
  SLATE_ARGUMENT(const FCyberlaneUiContext*, Context)
  SLATE_END_ARGS()

  void Construct(const FArguments& InArgs);

  /**
   * Label: the text shown, as the view words it ("Fully scripted", "no level"). LevelId: the level's id ("human",
   * "base", "noMovement", "full"), which decides the colours; empty or unknown gives the badge's base colours.
   */
  void SetLevel(cl::view::Text Label, cl::view::Text LevelId);

private:
  virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect, FSlateWindowElementList& OutDrawElements,
                        int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;

  const FCyberlaneUiContext* Context = nullptr;
  TSharedPtr<STextBlock> Label;
  CyberlaneUiText::FKept LabelKept;
  std::string LevelId;
  FLinearColor Line = FLinearColor::Transparent;
};

}  // namespace CyberlaneMenu
