// An inline chip: a bordered 18 px box with a short text and, optionally, content before it.
// Design: docs/unreal/modules/ui/tokens.md, section SChip, and "The rule of the shared controls".
// Browser reference: ui/components.css:123-126.
#pragma once

#include "CoreMinimal.h"
#include "CyberlaneUiContext.h"
#include "Widgets/DeclarativeSyntaxSupport.h"
#include "Widgets/SCompoundWidget.h"

class STextBlock;

/** One chip. No states, no pointer. */
class SCyberlaneChip : public SCompoundWidget {
public:
  SLATE_BEGIN_ARGS(SCyberlaneChip) : _Context(nullptr) {}
  /** The interface's context (style, scale); it outlives the widget. */
  SLATE_ARGUMENT(const FCyberlaneUiContext*, Context)
  SLATE_ARGUMENT(FText, Text)
  /** Content left of the text (an icon), 4 px from it. */
  SLATE_DEFAULT_SLOT(FArguments, Content)
  SLATE_END_ARGS()

  void Construct(const FArguments& InArgs);

  void SetText(const FText& InText);

private:
  virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect, FSlateWindowElementList& OutDrawElements,
                        int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;

  const FCyberlaneUiContext* Context = nullptr;
  TSharedPtr<STextBlock> Label;
};
