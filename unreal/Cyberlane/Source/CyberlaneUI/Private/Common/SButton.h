// The interface's button with its four treatments and the small size.
// Design: docs/unreal/modules/ui/tokens.md, section SButton, and "The rule of the shared controls".
// Browser reference: ui/components.css:40-67.
#pragma once

#include "CoreMinimal.h"
#include "SControl.h"
#include "Widgets/DeclarativeSyntaxSupport.h"

class STextBlock;

/** Surface treatment of a button, independent of its size. */
enum class ECyberlaneButtonVariant : uint8 {
  /** Raised fill, ink text and a 1 px line border. */
  Normal,
  /** The one action of a surface: accent fill with a cut top-right corner, upper case. */
  Primary,
  /** Text and border in the bad colour on a transparent fill. */
  Danger,
  /** Transparent fill and border, secondary ink. */
  Ghost
};

/** One button: a line of text, or the caller's content in its place. Disabled through Slate's IsEnabled. */
class SCyberlaneButton : public SCyberlaneControl {
public:
  SLATE_BEGIN_ARGS(SCyberlaneButton) : _Context(nullptr), _Variant(ECyberlaneButtonVariant::Normal), _IsSmall(false), _IsFocusable(true) {}
  /** The interface's context (style, scale); it outlives the widget. */
  SLATE_ARGUMENT(const FCyberlaneUiContext*, Context)
  /** The label, as the sheet words it (Primary shows it in upper case itself). */
  SLATE_ARGUMENT(FText, Text)
  SLATE_ARGUMENT(ECyberlaneButtonVariant, Variant)
  /** Small: least height 24 px, horizontal padding 8 px, text 11 px. Combines with every variant. */
  SLATE_ARGUMENT(bool, IsSmall)
  /** False for a button that must not hold the keyboard focus (buttons over the match). */
  SLATE_ARGUMENT(bool, IsFocusable)
  /** Fires on release over the button that was pressed, and on Enter or Space with the focus. */
  SLATE_EVENT(FSimpleDelegate, OnClicked)
  /** Content in place of the text (an icon with a text); it inherits the state's ink as its foreground colour. */
  SLATE_DEFAULT_SLOT(FArguments, Content)
  SLATE_END_ARGS()

  void Construct(const FArguments& InArgs);

  void SetText(const FText& InText);
  void SetVariant(ECyberlaneButtonVariant InVariant);
  void SetIsSmall(bool bInIsSmall);

private:
  virtual FCyberlaneControlTone ToneOf(const FCyberlaneControlState& State) const override;
  virtual void OnActivated() override;
  virtual int32 PaintFace(const CyberlaneUiBrushes::FPaint& Paint, const FCyberlaneControlTone& Tone, const FCyberlaneControlState& State) const override;
  /** Applies variant and size to the label and the box (font, case, padding, least height). */
  void Relayout();

  FText Text;
  ECyberlaneButtonVariant Variant = ECyberlaneButtonVariant::Normal;
  bool bSmall = false;
  FSimpleDelegate OnClicked;
  /** Null when the caller gave content. */
  TSharedPtr<STextBlock> Label;
  TSharedPtr<class SBox> Box;
};
