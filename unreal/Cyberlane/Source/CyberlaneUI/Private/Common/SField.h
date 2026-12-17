// The interface's text input and text area.
// Design: docs/unreal/modules/ui/tokens.md, section SField, and "The rule of the shared controls".
// Browser reference: ui/components.css:70-78.
#pragma once

#include "CoreMinimal.h"
#include "SControl.h"
#include "Types/SlateEnums.h"
#include "Widgets/DeclarativeSyntaxSupport.h"

class SEditableText;
class SMultiLineEditableText;
class STextBlock;

/** Told the whole text after every change the player typed (never by SetText). */
DECLARE_DELEGATE_OneParam(FOnCyberlaneFieldChanged, const FText&);
/** Told the text when the player ends the entry: Enter (a single line), or the field lost the focus. */
DECLARE_DELEGATE_TwoParams(FOnCyberlaneFieldCommitted, const FText&, ETextCommit::Type);

/**
 * One text field. While it has the keyboard focus no key reaches the game: every key event ends here. Escape leaves
 * the field (the focus goes back to the game's viewport) and closes nothing else; Tab moves the focus on.
 * The keyboard focus is the engine's editable text inside: the control itself is not focusable; its hover, border
 * and ring follow the rule of every control.
 */
class SCyberlaneField : public SCyberlaneControl {
public:
  SLATE_BEGIN_ARGS(SCyberlaneField) : _Context(nullptr), _IsMultiline(false), _MaxLength(0), _IsMono(false), _IsUpperCase(false) {}
  /** The interface's context (style, scale); it outlives the widget. */
  SLATE_ARGUMENT(const FCyberlaneUiContext*, Context)
  SLATE_ARGUMENT(FText, Text)
  /** The placeholder, shown in the style's third ink while the field is empty. */
  SLATE_ARGUMENT(FText, HintText)
  /** A text area: Enter breaks the line, the text wraps at the box's width. Fixed at construction. */
  SLATE_ARGUMENT(bool, IsMultiline)
  /** The most characters the field takes ("at most 16 characters"); 0 for no limit. */
  SLATE_ARGUMENT(int32, MaxLength)
  /** The mono face instead of the text face (a Program's script name). Fixed at construction. */
  SLATE_ARGUMENT(bool, IsMono)
  /** Typed letters become upper case (the room code). */
  SLATE_ARGUMENT(bool, IsUpperCase)
  SLATE_EVENT(FOnCyberlaneFieldChanged, OnTextChanged)
  SLATE_EVENT(FOnCyberlaneFieldCommitted, OnTextCommitted)
  SLATE_END_ARGS()

  void Construct(const FArguments& InArgs);

  FText GetText() const;
  /** Sets the text without telling OnTextChanged; does nothing while the text is the same (the caret stays). */
  void SetText(const FText& InText);
  void SetHintText(const FText& InHintText);
  /** Gives the field the keyboard focus with its ring, optionally with everything selected. */
  void TakeFieldFocus(bool bSelectAll = false);
  bool HasFieldFocus() const;

private:
  virtual FCyberlaneControlTone ToneOf(const FCyberlaneControlState& State) const override;
  virtual bool ShiftsWhenPressed() const override { return false; }
  virtual FReply OnMouseButtonDown(const FGeometry& Geometry, const FPointerEvent& Event) override;
  virtual FReply OnMouseButtonDoubleClick(const FGeometry& Geometry, const FPointerEvent& Event) override;
  virtual FReply OnMouseButtonUp(const FGeometry& Geometry, const FPointerEvent& Event) override;
  virtual FReply OnKeyDown(const FGeometry& Geometry, const FKeyEvent& Event) override;
  virtual FReply OnKeyUp(const FGeometry& Geometry, const FKeyEvent& Event) override;
  virtual FReply OnKeyChar(const FGeometry& Geometry, const FCharacterEvent& Event) override;
  virtual void OnFocusChanging(const FWeakWidgetPath& Previous, const FWidgetPath& Next, const FFocusEvent& Event) override;
  /** Escape and Tab before the editable text sees them. */
  FReply HandleEditKey(const FGeometry& Geometry, const FKeyEvent& Event);
  void HandleChanged(const FText& NewText);
  void HandleCommitted(const FText& NewText, ETextCommit::Type How);
  TSharedRef<SWidget> Editable() const;
  void SetEditableText(const FText& InText);

  int32 MaxLength = 0;
  bool bUpperCase = false;
  bool bHasFocus = false;
  /** True while SetText or the limit rewrites the text, so that the change is not told as the player's. */
  bool bSetting = false;
  FOnCyberlaneFieldChanged OnTextChanged;
  FOnCyberlaneFieldCommitted OnTextCommitted;
  TSharedPtr<SEditableText> Line;
  TSharedPtr<SMultiLineEditableText> Area;
  TSharedPtr<STextBlock> Hint;
};
