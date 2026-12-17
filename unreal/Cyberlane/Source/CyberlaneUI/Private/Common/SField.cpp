// The interface's text input and text area. Design: docs/unreal/modules/ui/tokens.md, section SField.
// Browser reference: ui/components.css:70-78.
#include "SField.h"

#include "Framework/Application/SlateApplication.h"
#include "Styling/CoreStyle.h"
#include "UiBrushes.h"
#include "UiText.h"
#include "Widgets/Input/SEditableText.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/SMultiLineEditableText.h"
#include "Widgets/Text/STextBlock.h"

namespace CyberlaneField {
// The browser's text area has no vertical padding (`padding: 0 var(--s-2)`): its first line starts under the border.
constexpr float AreaPadding = 1.f;

// The two engine styles the editable texts keep pointers to, per face: made once, alive for the process. The text
// takes the foreground colour, which the control sets by state.
const FEditableTextStyle& LineStyle(bool bMono) {
  static const FEditableTextStyle Styles[2] = {
      FEditableTextStyle(FCoreStyle::Get().GetWidgetStyle<FEditableTextStyle>("NormalEditableText"))
          .SetFont(FCyberlaneUiStyle::Get().Text(FCyberlaneUiStyle::Get().TSmall))
          .SetColorAndOpacity(FSlateColor::UseForeground()),
      FEditableTextStyle(FCoreStyle::Get().GetWidgetStyle<FEditableTextStyle>("NormalEditableText"))
          .SetFont(FCyberlaneUiStyle::Get().Mono(FCyberlaneUiStyle::Get().TSmall))
          .SetColorAndOpacity(FSlateColor::UseForeground())};
  return Styles[bMono ? 1 : 0];
}

const FTextBlockStyle& AreaStyle(bool bMono) {
  static const FTextBlockStyle Styles[2] = {
      FTextBlockStyle(FCoreStyle::Get().GetWidgetStyle<FTextBlockStyle>("NormalText"))
          .SetFont(FCyberlaneUiStyle::Get().Text(FCyberlaneUiStyle::Get().TSmall))
          .SetColorAndOpacity(FSlateColor::UseForeground()),
      FTextBlockStyle(FCoreStyle::Get().GetWidgetStyle<FTextBlockStyle>("NormalText"))
          .SetFont(FCyberlaneUiStyle::Get().Mono(FCyberlaneUiStyle::Get().TSmall))
          .SetColorAndOpacity(FSlateColor::UseForeground())};
  return Styles[bMono ? 1 : 0];
}
}  // namespace CyberlaneField

void SCyberlaneField::Construct(const FArguments& InArgs) {
  MaxLength = InArgs._MaxLength;
  bUpperCase = InArgs._IsUpperCase;
  OnTextChanged = InArgs._OnTextChanged;
  OnTextCommitted = InArgs._OnTextCommitted;
  // The control itself is never focused: the editable text inside is.
  ConstructControl(InArgs._Context, false);
  SetCursor(EMouseCursor::TextEditBeam);
  const FCyberlaneUiStyle& Tokens = Style();
  const bool bMono = InArgs._IsMono;

  TSharedPtr<SWidget> Edit;
  if (InArgs._IsMultiline) {
    Edit = SAssignNew(Area, SMultiLineEditableText)
               .TextStyle(&CyberlaneField::AreaStyle(bMono))
               .Text(InArgs._Text)
               .AutoWrapText(true)
               .LineHeightPercentage(CyberlaneUiText::LineHeight(1.4f, bMono))
               .AllowContextMenu(false)
               .OnKeyDownHandler(this, &SCyberlaneField::HandleEditKey)
               .OnTextChanged(this, &SCyberlaneField::HandleChanged)
               .OnTextCommitted(this, &SCyberlaneField::HandleCommitted);
  } else {
    Edit = SAssignNew(Line, SEditableText)
               .Style(&CyberlaneField::LineStyle(bMono))
               .Text(InArgs._Text)
               .AllowContextMenu(false)
               .OnKeyDownHandler(this, &SCyberlaneField::HandleEditKey)
               .OnTextChanged(this, &SCyberlaneField::HandleChanged)
               .OnTextCommitted(this, &SCyberlaneField::HandleCommitted);
  }
  const FMargin Padding = InArgs._IsMultiline ? FMargin(Tokens.S2, CyberlaneField::AreaPadding) : FMargin(Tokens.S2, 0.f);
  const EVerticalAlignment Vertical = InArgs._IsMultiline ? VAlign_Fill : VAlign_Center;
  ChildSlot[SNew(SBox).MinDesiredHeight(Tokens.HControl).Padding(Padding).VAlign(Vertical)
                [SNew(SOverlay) +
                 SOverlay::Slot()[SAssignNew(Hint, STextBlock)
                                      .Font(bMono ? Tokens.Mono(Tokens.TSmall) : Tokens.Text(Tokens.TSmall))
                                      .ColorAndOpacity(Tokens.CInk3)
                                      .Visibility(EVisibility::HitTestInvisible)
                                      .Text(InArgs._HintText)] +
                 SOverlay::Slot()[Edit.ToSharedRef()]]];
  Hint->SetVisibility(InArgs._Text.IsEmpty() ? EVisibility::HitTestInvisible : EVisibility::Hidden);
}

TSharedRef<SWidget> SCyberlaneField::Editable() const {
  return Line ? StaticCastSharedRef<SWidget>(Line.ToSharedRef()) : StaticCastSharedRef<SWidget>(Area.ToSharedRef());
}

FText SCyberlaneField::GetText() const {
  return Line ? Line->GetText() : Area->GetText();
}

void SCyberlaneField::SetEditableText(const FText& InText) {
  TGuardValue<bool> Guard(bSetting, true);
  if (Line) {
    Line->SetText(InText);
  } else {
    Area->SetText(InText);
  }
  Hint->SetVisibility(InText.IsEmpty() ? EVisibility::HitTestInvisible : EVisibility::Hidden);
}

void SCyberlaneField::SetText(const FText& InText) {
  if (!GetText().EqualTo(InText)) {
    SetEditableText(InText);
  }
}

void SCyberlaneField::SetHintText(const FText& InHintText) {
  if (!Hint->GetText().EqualTo(InHintText)) {
    Hint->SetText(InHintText);
  }
}

void SCyberlaneField::TakeFieldFocus(bool bSelectAll) {
  if (!FSlateApplication::IsInitialized()) {
    return;
  }
  FSlateApplication::Get().SetKeyboardFocus(Editable(), EFocusCause::SetDirectly);
  if (bSelectAll && Line) {
    Line->SelectAllText();
  }
}

bool SCyberlaneField::HasFieldFocus() const {
  return bHasFocus;
}

void SCyberlaneField::HandleChanged(const FText& NewText) {
  if (bSetting) {
    return;
  }
  // The limit and the case are applied to what was typed or pasted, then the result is told once.
  FString Kept = NewText.ToString();
  if (bUpperCase) {
    Kept.ToUpperInline();
  }
  if (MaxLength > 0 && Kept.Len() > MaxLength) {
    Kept.LeftInline(MaxLength);
  }
  FText Told = NewText;
  if (!Kept.Equals(NewText.ToString(), ESearchCase::CaseSensitive)) {
    Told = FText::FromString(Kept);
    SetEditableText(Told);
  }
  Hint->SetVisibility(Told.IsEmpty() ? EVisibility::HitTestInvisible : EVisibility::Hidden);
  OnTextChanged.ExecuteIfBound(Told);
}

void SCyberlaneField::HandleCommitted(const FText& NewText, ETextCommit::Type How) {
  if (How == ETextCommit::OnEnter || How == ETextCommit::OnUserMovedFocus) {
    OnTextCommitted.ExecuteIfBound(NewText, How);
  }
}

FReply SCyberlaneField::HandleEditKey(const FGeometry& /*Geometry*/, const FKeyEvent& Event) {
  if (Event.GetKey() == EKeys::Escape) {
    // Escape leaves the field and closes nothing: the game's own Escape cascade does not see this press.
    FSlateApplication::Get().SetAllUserFocusToGameViewport(EFocusCause::Cleared);
    return FReply::Handled();
  }
  if (Event.GetKey() == EKeys::Tab) {
    return FReply::Handled().SetNavigation(Event.IsShiftDown() ? EUINavigation::Previous : EUINavigation::Next, ENavigationGenesis::Keyboard);
  }
  return FReply::Unhandled();
}

// Every key event the editable text did not take ends here, down and up alike: while a field has the focus the game
// sees no key (a Tab whose press went through and whose release did not left the scoreboard up).
FReply SCyberlaneField::OnKeyDown(const FGeometry& /*Geometry*/, const FKeyEvent& /*Event*/) {
  return bHasFocus ? FReply::Handled() : FReply::Unhandled();
}

FReply SCyberlaneField::OnKeyUp(const FGeometry& /*Geometry*/, const FKeyEvent& /*Event*/) {
  return bHasFocus ? FReply::Handled() : FReply::Unhandled();
}

FReply SCyberlaneField::OnKeyChar(const FGeometry& /*Geometry*/, const FCharacterEvent& /*Event*/) {
  return bHasFocus ? FReply::Handled() : FReply::Unhandled();
}

// A press on the field's padding puts the caret into the text, as a click on an input's padding does; no button
// goes through to the match under the field.
FReply SCyberlaneField::OnMouseButtonDown(const FGeometry& /*Geometry*/, const FPointerEvent& Event) {
  if (Event.GetEffectingButton() == EKeys::LeftMouseButton && IsEnabled()) {
    return FReply::Handled().SetUserFocus(Editable(), EFocusCause::Mouse);
  }
  return FReply::Handled();
}

FReply SCyberlaneField::OnMouseButtonDoubleClick(const FGeometry& Geometry, const FPointerEvent& Event) {
  return OnMouseButtonDown(Geometry, Event);
}

FReply SCyberlaneField::OnMouseButtonUp(const FGeometry& /*Geometry*/, const FPointerEvent& /*Event*/) {
  return FReply::Handled();
}

void SCyberlaneField::OnFocusChanging(const FWeakWidgetPath& /*Previous*/, const FWidgetPath& Next, const FFocusEvent& Event) {
  const bool bNow = Next.IsValid() && Next.ContainsWidget(&Editable().Get());
  if (bNow != bHasFocus) {
    bHasFocus = bNow;
    SetShowsFocusRing(bNow && IsKeyboardFocus(Event.GetCause()));
    Restyle();
  } else if (bNow && Event.GetCause() != EFocusCause::WindowActivate) {
    SetShowsFocusRing(IsKeyboardFocus(Event.GetCause()));
  }
}

// Fill, border and text. In the browser's cascade `input:hover:not(:disabled)` outweighs `input:focus`: a focused
// field under the pointer shows the strong line, not the accent.
FCyberlaneControlTone SCyberlaneField::ToneOf(const FCyberlaneControlState& State) const {
  const FCyberlaneUiStyle& S = Style();
  if (!State.bEnabled) return {FLinearColor::Transparent, S.CLine, S.CInk2};
  if (State.bHovered) return {S.CBg, S.CLineStrong, S.CInk};
  return {S.CBg, bHasFocus ? S.CAccent : S.CLine, S.CInk};
}
