// The interface's drop-down: a field with an arrow that opens a list of its options.
// Design: docs/unreal/modules/ui/tokens.md, section SSelect, and "The rule of the shared controls".
// Browser reference: ui/components.css:79-84.
#pragma once

#include "CoreMinimal.h"
#include "SControl.h"
#include "Widgets/DeclarativeSyntaxSupport.h"

class SMenuAnchor;
class STextBlock;

/** Told the index of the option the player chose (never by SetSelectedIndex). */
DECLARE_DELEGATE_OneParam(FOnCyberlaneSelectChanged, int32);

/**
 * One choice out of a list of labels. The closed box shows the chosen label. A click, Enter or Space opens the list
 * under it; while it is open Up and Down move a mark, Enter chooses the marked option, a click chooses the clicked
 * one, Escape or a click elsewhere closes without a choice. On the closed box Up and Down choose the neighbouring
 * option at once, as the browser's select did. The keyboard focus stays on the box while the list is open.
 */
class SCyberlaneSelect : public SCyberlaneControl {
public:
  SLATE_BEGIN_ARGS(SCyberlaneSelect) : _Context(nullptr), _SelectedIndex(INDEX_NONE), _IsFocusable(true) {}
  /** The interface's context (style, scale); it outlives the widget. */
  SLATE_ARGUMENT(const FCyberlaneUiContext*, Context)
  /** The options' labels in the order shown. */
  SLATE_ARGUMENT(TArray<FText>, Options)
  /** The chosen option's index; INDEX_NONE shows an empty box. */
  SLATE_ARGUMENT(int32, SelectedIndex)
  SLATE_ARGUMENT(bool, IsFocusable)
  SLATE_EVENT(FOnCyberlaneSelectChanged, OnSelectionChanged)
  SLATE_END_ARGS()

  void Construct(const FArguments& InArgs);

  /** Replaces the options when they differ; the chosen index stays when it still exists, else it becomes INDEX_NONE. Closes an open list. */
  void SetOptions(const TArray<FText>& InOptions);
  /** Sets the choice without telling OnSelectionChanged (the caller knows). */
  void SetSelectedIndex(int32 InSelectedIndex);
  int32 GetSelectedIndex() const { return SelectedIndex; }
  bool IsOpen() const;
  void SetIsOpen(bool bInIsOpen);

private:
  virtual FCyberlaneControlTone ToneOf(const FCyberlaneControlState& State) const override;
  virtual void OnActivated() override;
  virtual bool OnControlKey(const FKey& Key) override;
  virtual int32 PaintFace(const CyberlaneUiBrushes::FPaint& Paint, const FCyberlaneControlTone& Tone, const FCyberlaneControlState& State) const override;
  virtual bool ShiftsWhenPressed() const override { return false; }
  /** The player chose an option: stores it, closes the list, tells OnSelectionChanged when it differs. */
  void Choose(int32 Index);
  /** The open list's content, made when it opens. */
  TSharedRef<SWidget> MakeList();
  void HandleOpenChanged(bool bNowOpen);
  /** Moves the open list's mark. */
  void Mark(int32 Index);

  TArray<FText> Options;
  int32 SelectedIndex = INDEX_NONE;
  /** The option the keyboard marks while the list is open. */
  int32 Marked = INDEX_NONE;
  FOnCyberlaneSelectChanged OnSelectionChanged;
  TSharedPtr<STextBlock> Caption;
  TSharedPtr<SMenuAnchor> Anchor;
  /** The open list's rows; empty while it is closed. */
  TArray<TSharedPtr<SCyberlaneControl>> Rows;
};
