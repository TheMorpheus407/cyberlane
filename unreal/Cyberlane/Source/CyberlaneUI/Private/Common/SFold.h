// A fold: a summary row with a chevron at its right end, and content shown while the fold is open.
// Design: docs/unreal/modules/ui/tokens.md, section SFold, and "The rule of the shared controls".
// Browser reference: ui/components.css:148-156; how its callers used `open`: menu/shell.ts:25-33, lobby.ts:254.
#pragma once

#include "CoreMinimal.h"
#include "CyberlaneUiContext.h"
#include "Widgets/DeclarativeSyntaxSupport.h"
#include "Widgets/SCompoundWidget.h"

/** Told the new state after the fold opened or closed, by the player or by SetIsOpen. */
DECLARE_DELEGATE_OneParam(FOnCyberlaneFoldOpenChanged, bool);

/**
 * One fold. A click, Enter or Space on the summary toggles; opening and closing are instant. The open state is the
 * fold's own: a screen sets it (SetIsOpen), reads it (IsOpen) and is told every change (OnOpenChanged: also the ones
 * it made itself, as the browser's `toggle` event; setting the state it already has tells nothing).
 * The content is made by the caller once and collapsed while closed; it is not rebuilt.
 */
class SCyberlaneFold : public SCompoundWidget {
public:
  SLATE_BEGIN_ARGS(SCyberlaneFold) : _Context(nullptr), _IsOpen(false), _IsFocusable(true) {}
  /** The interface's context (style, scale); it outlives the widget. */
  SLATE_ARGUMENT(const FCyberlaneUiContext*, Context)
  /** The state at construction; OnOpenChanged is not told of it. */
  SLATE_ARGUMENT(bool, IsOpen)
  /** Whether the summary takes the keyboard focus. */
  SLATE_ARGUMENT(bool, IsFocusable)
  SLATE_EVENT(FOnCyberlaneFoldOpenChanged, OnOpenChanged)
  /** The summary row's content, left of the chevron (items centred, gap 8 px between it and the chevron). */
  SLATE_NAMED_SLOT(FArguments, Summary)
  SLATE_DEFAULT_SLOT(FArguments, Content)
  SLATE_END_ARGS()

  void Construct(const FArguments& InArgs);

  void SetIsOpen(bool bInIsOpen);
  bool IsOpen() const { return bOpen; }
  /** Gives the summary the keyboard focus with its ring. */
  void TakeFocus();

private:
  void Toggle();

  const FCyberlaneUiContext* Context = nullptr;
  bool bOpen = false;
  FOnCyberlaneFoldOpenChanged OnOpenChanged;
  TSharedPtr<class SCyberlaneControl> SummaryRow;
  TSharedPtr<class SBox> ContentBox;
};
