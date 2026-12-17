// The interface's passive pieces: the panel and its kin (frame, card, note, alert), a panel's head, a list's row,
// the progress bar, and the label and body helpers.
// Design: docs/unreal/modules/ui/tokens.md, section SPanel, and "The rule of the shared controls".
// Browser reference: ui/components.css:10-37 (label, panel, frame, head, body), 134-136 (row), 139 (card),
// 142-145 (bar), 162-163 (note, alert).
#pragma once

#include "CoreMinimal.h"
#include "CyberlaneUiContext.h"
#include "Widgets/DeclarativeSyntaxSupport.h"
#include "Widgets/SCompoundWidget.h"
#include "Widgets/SLeafWidget.h"

class STextBlock;

/** Which surround an SCyberlanePanel draws. Fixed at construction. */
enum class ECyberlanePanelKind : uint8 {
  /** `.ui-panel`: the cut panel in the panel fill; content is clipped to the cut outline. */
  Panel,
  /** `.ui-frame`: the same drawing in the glass fill behind content that may stand outside. */
  Frame,
  /** `.ui-card`: panel fill, strong 1 px border, padding 12 px, small text. */
  Card,
  /** `.ui-note`: secondary small text behind a 2 px strong line at the left, 8 px from it. */
  Note,
  /** `.ui-alert`: bad-colour text of weight 600 on the bad wash, 1 px bad line, padding 8 px 12 px. */
  Alert
};

/**
 * A surround with one content: either the caller's widget, or a text in the kind's own text style (Card, Note,
 * Alert: wrapped at the box's width). An alert that holds a text and a button takes both as its content widget.
 */
class SCyberlanePanel : public SCompoundWidget {
public:
  SLATE_BEGIN_ARGS(SCyberlanePanel) : _Context(nullptr), _Kind(ECyberlanePanelKind::Panel) {}
  /** The interface's context (style, scale); it outlives the widget. */
  SLATE_ARGUMENT(const FCyberlaneUiContext*, Context)
  SLATE_ARGUMENT(ECyberlanePanelKind, Kind)
  /** The text of a card, note or alert without content of its own. */
  SLATE_ARGUMENT(FText, Text)
  /** The content; given, it stands in place of Text. Its text blocks inherit the kind's ink as foreground colour. */
  SLATE_DEFAULT_SLOT(FArguments, Content)
  SLATE_END_ARGS()

  void Construct(const FArguments& InArgs);

  /** Shows a text in the kind's style in place of whatever was shown. */
  void SetText(const FText& InText);
  /** Shows a widget in place of whatever was shown. */
  void SetContent(const TSharedRef<SWidget>& InContent);

private:
  virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect, FSlateWindowElementList& OutDrawElements,
                        int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;

  const FCyberlaneUiContext* Context = nullptr;
  ECyberlanePanelKind Kind = ECyberlanePanelKind::Panel;
  FText Text;
  /** Null while a caller's widget is shown. */
  TSharedPtr<STextBlock> TextBlock;
  TSharedPtr<class SBox> Box;
};

/** `.ui-panel-head`: a 28 px row with the 6 px accent square, the title in upper case and a hairline below. */
class SCyberlanePanelHead : public SCompoundWidget {
public:
  SLATE_BEGIN_ARGS(SCyberlanePanelHead) : _Context(nullptr), _ContentAlign(HAlign_Left) {}
  SLATE_ARGUMENT(const FCyberlaneUiContext*, Context)
  SLATE_ARGUMENT(FText, Text)
  /** Where the content stands in the row's room after the title: Left (8 px from the title, as a flex row), Right (`margin-left: auto`) or Fill. */
  SLATE_ARGUMENT(EHorizontalAlignment, ContentAlign)
  /** What follows the title in the row. */
  SLATE_DEFAULT_SLOT(FArguments, Content)
  SLATE_END_ARGS()

  void Construct(const FArguments& InArgs);
  void SetText(const FText& InText);

private:
  virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect, FSlateWindowElementList& OutDrawElements,
                        int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;

  const FCyberlaneUiContext* Context = nullptr;
  TSharedPtr<STextBlock> Title;
};

/**
 * `.ui-row`: a row of a table or list, least height 32 px, horizontal padding 8 px, a hairline above (none on the
 * first row); the own or chosen row on the accent wash with a 2 px accent bar inside its left edge.
 * The cells are the caller's content (a horizontal box whose cells stand `Style.S2` apart, centred vertically).
 */
class SCyberlaneRow : public SCompoundWidget {
public:
  SLATE_BEGIN_ARGS(SCyberlaneRow) : _Context(nullptr), _IsFirst(false), _IsChosen(false) {}
  SLATE_ARGUMENT(const FCyberlaneUiContext*, Context)
  /** The first row of its list has no line above. */
  SLATE_ARGUMENT(bool, IsFirst)
  /** `.me` or `.chosen`. */
  SLATE_ARGUMENT(bool, IsChosen)
  SLATE_DEFAULT_SLOT(FArguments, Content)
  SLATE_END_ARGS()

  void Construct(const FArguments& InArgs);
  void SetIsFirst(bool bInIsFirst);
  void SetIsChosen(bool bInIsChosen);
  bool IsChosen() const { return bChosen; }

private:
  virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect, FSlateWindowElementList& OutDrawElements,
                        int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;

  const FCyberlaneUiContext* Context = nullptr;
  bool bFirst = false;
  bool bChosen = false;
};

/** `.ui-bar`: a 14 px progress bar: void track, hairline border, a fill from the left, a centred text over both. */
class SCyberlaneBar : public SLeafWidget {
public:
  SLATE_BEGIN_ARGS(SCyberlaneBar) : _Context(nullptr), _Fraction(0.f), _FillColour(FLinearColor::Transparent) {}
  SLATE_ARGUMENT(const FCyberlaneUiContext*, Context)
  /** The fill's share of the inner width, 0 to 1. */
  SLATE_ARGUMENT(float, Fraction)
  /** The fill's colour: the caller's (a meaning colour of the style). */
  SLATE_ARGUMENT(FLinearColor, FillColour)
  SLATE_ARGUMENT(FText, Text)
  SLATE_END_ARGS()

  void Construct(const FArguments& InArgs);
  void SetFraction(float InFraction);
  void SetFillColour(const FLinearColor& InFillColour);
  void SetText(const FText& InText);

private:
  virtual FVector2D ComputeDesiredSize(float LayoutScaleMultiplier) const override;
  virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect, FSlateWindowElementList& OutDrawElements,
                        int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;

  const FCyberlaneUiContext* Context = nullptr;
  float Fraction = 0.f;
  FLinearColor FillColour = FLinearColor::Transparent;
  FText Text;
  /** The text's size in Slate units, measured when the text is set. */
  FVector2D TextSize = FVector2D::ZeroVector;
};

namespace CyberlanePanel {
/** `.ui-label`: the text in upper case in the style's Label font and third ink (section heads, column heads, field names). */
TSharedRef<STextBlock> Label(const FCyberlaneUiContext& Context, const FText& Text);
/** A line of small text in the style's ink (`--t-small`): what cards, rows and forms are mostly made of. */
TSharedRef<STextBlock> Small(const FCyberlaneUiContext& Context, const FText& Text);
/** `.ui-panel-body`: the content inside the body's 12 px padding. */
TSharedRef<SWidget> Body(const FCyberlaneUiContext& Context, const TSharedRef<SWidget>& Content);
}  // namespace CyberlanePanel
