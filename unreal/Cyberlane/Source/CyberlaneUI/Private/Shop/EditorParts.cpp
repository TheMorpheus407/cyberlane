// The small pieces of the Program editor (Editor.h): button looks, the form's text field, the bulleted error list,
// the flash ring, and what the form's host does for its cards.
// Design: docs/unreal/modules/ui/shop.md, EditorForm.cpp ("The form"), EditorCard.cpp ("Flashes"), EditorParam.cpp.
// Browser reference: packages/client/src/shop/editor.css (.ed button, .ed input, .ed-errors, .ed-flash), editor.ts.
#include "Editor.h"

#include "Framework/Application/SlateApplication.h"
#include "Widgets/Input/SEditableText.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"

namespace EditorParts {
namespace {
constexpr double FlashSeconds = 0.65;
constexpr float FlashRing = 2.f;

FCyberlaneControlTone Tone(const FLinearColor& Fill, const FLinearColor& Line, const FLinearColor& Ink) {
  return {Fill, Line, Ink};
}
}  // namespace

FShopButtonLook ButtonLook(const FCyberlaneUiContext& Ui, float MinHeight, float PaddingX, float FontPx) {
  const FCyberlaneUiStyle& S = *Ui.Style;
  FShopButtonLook Look;
  Look.Normal = Tone(S.CRaised, S.CLine, S.CInk);
  Look.Hovered = Tone(S.CHover, S.CLineStrong, S.CInk);
  Look.Disabled = Tone(FLinearColor::Transparent, S.CLine, S.CInk3);
  Look.Selected = Look.Normal;
  Look.Padding = FMargin(PaddingX, 0.f);
  Look.MinSize = FVector2D(0., MinHeight);
  Look.Font = S.Text(FontPx, 600);
  return Look;
}

FShopButtonLook IconButtonLook(const FCyberlaneUiContext& Ui, bool bDanger) {
  const FCyberlaneUiStyle& S = *Ui.Style;
  constexpr float Side = 24.f;
  FShopButtonLook Look = ButtonLook(Ui, Side, 6.f);
  Look.Normal = Tone(FLinearColor::Transparent, S.CLine, S.CInk2);
  Look.Hovered = bDanger ? Tone(S.CHover, S.CBad, S.CBad) : Tone(S.CHover, S.CLineStrong, S.CInk2);
  Look.Selected = Look.Normal;
  Look.MinSize = FVector2D(Side, Side);
  return Look;
}

FShopButtonLook AddButtonLook(const FCyberlaneUiContext& Ui) {
  const FCyberlaneUiStyle& S = *Ui.Style;
  constexpr float Height = 24.f;
  FShopButtonLook Look = ButtonLook(Ui, Height, 10.f);
  Look.Normal = Tone(FLinearColor::Transparent, S.CLineStrong, S.CInk2);
  Look.Hovered = Tone(FLinearColor::Transparent, S.CAccent, S.CInk);
  Look.Selected = Look.Normal;
  return Look;
}

FShopButtonLook SetChipLook(const FCyberlaneUiContext& Ui) {
  const FCyberlaneUiStyle& S = *Ui.Style;
  constexpr float Height = 22.f, ChipPx = 11.5f;
  FShopButtonLook Look = ButtonLook(Ui, Height, 8.f, ChipPx);
  Look.Normal = Tone(FLinearColor::Transparent, S.CLine, S.CInk2);
  Look.Hovered = Tone(S.CHover, S.CLineStrong, S.CInk2);
  Look.Selected = Tone(S.CAccentWash, S.CAccent, S.CInk);
  // A read-only form keeps its chips readable (opacity 0.85 is the form's).
  Look.Disabled = Look.Normal;
  return Look;
}

FShopButtonLook QuietLook(const FCyberlaneUiContext& Ui, float MinHeight, float PaddingX, float FontPx) {
  const FCyberlaneUiStyle& S = *Ui.Style;
  FShopButtonLook Look = ButtonLook(Ui, MinHeight, PaddingX, FontPx);
  Look.Normal = Tone(FLinearColor::Transparent, S.CLine, S.CInk2);
  Look.Hovered = Tone(S.CHover, S.CLineStrong, S.CInk);
  Look.Selected = Look.Normal;
  return Look;
}

FShopButtonLook LinkLook(const FCyberlaneUiContext& Ui) {
  const FCyberlaneUiStyle& S = *Ui.Style;
  const FLinearColor Clear = FLinearColor::Transparent;
  constexpr float BodyPx = 13.f;
  FShopButtonLook Look;
  Look.Normal = Tone(Clear, Clear, S.CAccent);
  Look.Hovered = Look.Normal;
  Look.Disabled = Look.Normal;
  Look.Selected = Look.Normal;
  Look.Font = S.Text(BodyPx);
  Look.bUnderlined = true;
  return Look;
}

FSlateFontInfo SmallLabelFont(const FCyberlaneUiStyle& Style) {
  constexpr float Px = 10.f, Tracking = 0.14f;
  return Style.Text(Px, 700, Tracking);
}

void PaintFlash(const ShopPaint::FPaint& Paint, const FSlateRect& Rect, const FLinearColor& Colour, float Progress) {
  if (Progress < 0.f || Progress >= 1.f) return;
  // CSS: box-shadow 0 0 0 2px colour to 0 0 0 0 transparent.
  const float Left = 1.f - Progress;
  const float Width = FlashRing * Left;
  ShopPaint::Box(Paint, Rect.ExtendBy(Width), FLinearColor::Transparent, Colour.CopyWithNewOpacity(Colour.A * Left), Width, 0.f);
}

float EaseOut(float T) {
  const float Inverse = 1.f - FMath::Clamp(T, 0.f, 1.f);
  return 1.f - Inverse * Inverse;
}

double AppSeconds() {
  return FSlateApplication::Get().GetCurrentTime();
}

FString NumberText(double Value) {
  FString Text = FString::Printf(TEXT("%.6f"), Value);
  // "0.300000" reads "0.3", "12.000000" reads "12".
  while (Text.EndsWith(TEXT("0"))) Text.LeftChopInline(1);
  if (Text.EndsWith(TEXT("."))) Text.LeftChopInline(1);
  return Text == TEXT("-0") ? FString(TEXT("0")) : Text;
}

FLinearColor EdgeColour(const FCyberlaneUiStyle& Style, cl::view::BlockKind Kind, bool bRoot) {
  const FShopPalette& P = FShopPalette::Get();
  if (bRoot) return Style.CAccent;
  switch (Kind) {
    case cl::view::BlockKind::Delivery:
      return P.EdgeDelivery;
    case cl::view::BlockKind::Effect:
      return P.EdgeEffect;
    case cl::view::BlockKind::Action:
      return P.EdgeAction;
    case cl::view::BlockKind::Condition:
      return P.EdgeCondition;
    case cl::view::BlockKind::Other:
      break;
  }
  return Style.CInk3;
}

TSharedRef<SWidget> PartialBadge(const FCyberlaneUiStyle& Style) {
  constexpr float Px = 10.5f, Tracking = 0.05f;
  FShopBoxLook Look;
  Look.Border = Style.CWarn;
  return SNew(SShopBox).Look(Look).Padding(FMargin(4.f, 0.f))[
      SNew(STextBlock).Text(CyberlaneUiText::Upper(INVTEXT("partial"))).Font(Style.Text(Px, 400, Tracking)).ColorAndOpacity(Style.CWarn)];
}

}  // namespace EditorParts

FShopBoxLook EditorViews::AreaLook() {
  const FShopPalette& P = FShopPalette::Get();
  FShopBoxLook Look;
  Look.Gradient = &P.PanelBg;
  Look.Border = P.Line;
  Look.Round(4.f);
  return Look;
}

// ---- FEditorHost

void FEditorHost::OpenMenu(const std::string& Path, const std::string& Slot) {
  MenuPath = Path;
  MenuSlot = Slot;
  bMenuWantsFocus = true;
}

void FEditorHost::CloseMenu(bool bRefocus) {
  if (!IsMenuOpen()) return;
  MenuPath.clear();
  MenuSlot.clear();
  bMenuWantsFocus = false;
  if (const TSharedPtr<SWidget> Button = MenuButton.Pin(); bRefocus && Button) FSlateApplication::Get().SetKeyboardFocus(Button, EFocusCause::SetDirectly);
  MenuControl.Reset();
  MenuButton.Reset();
}

void FEditorHost::Undo() const {
  if (!bReadOnly && !IsMenuOpen()) Send(cl::view::EditorUndo{});
}

void FEditorHost::Redo() const {
  if (!bReadOnly && !IsMenuOpen()) Send(cl::view::EditorRedo{});
}

void FEditorHost::Escape() {
  if (IsMenuOpen()) {
    CloseMenu(true);
  } else {
    Env->SendClose();
  }
}

// ---- SEditorField

void SEditorField::Construct(const FArguments& InArgs) {
  Host = InArgs._Host;
  bNumber = InArgs._IsNumber;
  Sanitise = InArgs._Sanitise;
  OnChanged = InArgs._OnChanged;
  OnCommitted = InArgs._OnCommitted;
  OnStep = InArgs._OnStep;
  const FCyberlaneUiStyle& Style = Host->Style();
  ChildSlot[SNew(SBox).MinDesiredHeight(InArgs._MinHeight).Padding(InArgs._Padding).VAlign(VAlign_Center)[
      SAssignNew(Line, SEditableText)
          .Font(InArgs._Font)
          .ColorAndOpacity(Style.CInk)
          .HintText(InArgs._HintText)
          .Justification(InArgs._IsRightAligned ? ETextJustify::Right : ETextJustify::Left)
          .ClearKeyboardFocusOnCommit(false)
          .SelectAllTextWhenFocused(false)
          .OnIsTypedCharValid(this, &SEditorField::AllowsChar)
          .OnTextChanged(this, &SEditorField::HandleChanged)
          .OnTextCommitted(this, &SEditorField::HandleCommitted)]];
}

void SEditorField::SetText(const FString& InText, bool bEvenWhileTyping) {
  // What the player is typing is not overwritten by the frame that follows his own change.
  if ((HasFocus() && !bEvenWhileTyping) || Line->GetText().ToString() == InText) return;
  TGuardValue<bool> Guard(bSetting, true);
  Line->SetText(FText::FromString(InText));
}

FString SEditorField::GetText() const {
  return Line->GetText().ToString();
}

void SEditorField::Flash() {
  FlashedAt = EditorParts::AppSeconds();
}

void SEditorField::TakeFocus() {
  FSlateApplication::Get().SetKeyboardFocus(Line, EFocusCause::SetDirectly);
}

bool SEditorField::HasFocus() const {
  return Line->HasKeyboardFocus();
}

bool SEditorField::AllowsChar(TCHAR Char) const {
  // A number field has no spin buttons and takes what a number is written with.
  return !bNumber || FChar::IsDigit(Char) || Char == TEXT('.') || Char == TEXT(',') || Char == TEXT('-') || Char == TEXT('+') || Char == TEXT('e') ||
         Char == TEXT('E');
}

void SEditorField::HandleChanged(const FText& NewText) {
  if (bSetting) return;
  FString Text = NewText.ToString();
  if (Sanitise) {
    const FString Clean = Sanitise(Text);
    if (Clean != Text) {
      // What was typed did not stand as typed: the field shows what it became and flashes.
      TGuardValue<bool> Guard(bSetting, true);
      Line->SetText(FText::FromString(Clean));
      Flash();
      Text = Clean;
    }
  }
  OnChanged.ExecuteIfBound(Text);
}

void SEditorField::HandleCommitted(const FText& NewText, ETextCommit::Type How) {
  if (How == ETextCommit::OnEnter || How == ETextCommit::OnUserMovedFocus) OnCommitted.ExecuteIfBound(NewText.ToString());
}

int32 SEditorField::OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect, FSlateWindowElementList& OutDrawElements,
                            int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const {
  const FCyberlaneUiStyle& Style = Host->Style();
  const bool bEnabled = ShouldBeEnabled(bParentEnabled);
  const ShopPaint::FPaint Paint{OutDrawElements, LayerId, AllottedGeometry, InWidgetStyle.GetColorAndOpacityTint().A};
  const FSlateRect Rect = ShopPaint::Whole(AllottedGeometry);
  // The shared field's states; a bad entry outweighs them.
  const FLinearColor& Border = bBad ? Style.CBad : !bEnabled ? Style.CLine : IsHovered() ? Style.CLineStrong : HasFocus() ? Style.CAccent : Style.CLine;
  ShopPaint::Box(Paint, Rect, bEnabled ? Style.CBg : FLinearColor::Transparent, Border, 1.f, 0.f);
  if (bErrorMark) {
    ShopPaint::Box(Paint, Rect, FShopPalette::Get().ErrorMarkFill, FLinearColor::Transparent, 0.f, 0.f);
    ShopPaint::Box(Paint, Rect.ExtendBy(1.f), FLinearColor::Transparent, Style.CBad, 1.f, 0.f);
  }
  if (FlashedAt >= 0.) {
    const float Progress = static_cast<float>((EditorParts::AppSeconds() - FlashedAt) / EditorParts::FlashSeconds);
    EditorParts::PaintFlash(Paint, Rect, Style.CGold, EditorParts::EaseOut(Progress));
  }
  return SCompoundWidget::OnPaint(Args, AllottedGeometry, MyCullingRect, OutDrawElements, LayerId + 1, InWidgetStyle, bEnabled);
}

FReply SEditorField::OnPreviewKeyDown(const FGeometry&, const FKeyEvent& Event) {
  if (!HasFocus()) return FReply::Unhandled();
  const FKey Key = Event.GetKey();
  if (Key == EKeys::Escape) {
    Host->Escape();
    return FReply::Handled();
  }
  if (!bNumber) return FReply::Unhandled();
  if (Key == EKeys::Up || Key == EKeys::Down) {
    OnStep.ExecuteIfBound(Key == EKeys::Up ? 1 : -1);
    return FReply::Handled();
  }
  // A number field does not keep Z and Y: they undo and redo, once per press.
  const bool bPlain = !Event.IsControlDown() && !Event.IsAltDown() && !Event.IsCommandDown();
  if (bPlain && (Key == EKeys::Z || Key == EKeys::Y)) {
    if (!Event.IsRepeat()) {
      if (Key == EKeys::Z) {
        Host->Undo();
      } else {
        Host->Redo();
      }
    }
    return FReply::Handled();
  }
  return FReply::Unhandled();
}

FReply SEditorField::OnKeyDown(const FGeometry&, const FKeyEvent& Event) {
  // What the editable text did not take ends here, except Tab, which moves the focus on.
  return HasFocus() && Event.GetKey() != EKeys::Tab ? FReply::Handled() : FReply::Unhandled();
}

FReply SEditorField::OnKeyUp(const FGeometry&, const FKeyEvent& Event) {
  return HasFocus() && Event.GetKey() != EKeys::Tab ? FReply::Handled() : FReply::Unhandled();
}

FReply SEditorField::OnMouseButtonDown(const FGeometry&, const FPointerEvent& Event) {
  if (Event.GetEffectingButton() == EKeys::LeftMouseButton && IsEnabled()) TakeFocus();
  return FReply::Handled();
}

// ---- SEditorBullets

void SEditorBullets::Construct(const FArguments& InArgs) {
  Host = InArgs._Host;
  bBoxed = InArgs._IsBoxed;
  FShopBoxLook Look;
  if (bBoxed) Look.Fill = FShopPalette::Get().ErrorListFill;
  // Boxed: margin 6 px 0 2 px, padding 5 px 8 px 5 px 22 px. Loose (the banner's): 4 px above, indented 18 px.
  ChildSlot.Padding(bBoxed ? FMargin(0.f, 6.f, 0.f, 2.f) : FMargin(0.f, 4.f, 0.f, 0.f))[
      SNew(SShopBox).Look(Look).Padding(bBoxed ? FMargin(8.f, 5.f) : FMargin(4.f, 0.f))[SAssignNew(Rows, SVerticalBox)]];
  SetVisibility(EVisibility::Collapsed);
}

void SEditorBullets::Set(cl::view::List<cl::view::Text> Lines) {
  uint32 Hash = static_cast<uint32>(Lines.size());
  for (const cl::view::Text Line : Lines) Hash = HashCombineFast(Hash, FCrc::MemCrc32(Line.data(), static_cast<int32>(Line.size())));
  if (bSet && Hash == Shown) return;
  bSet = true;
  Shown = Hash;
  const FCyberlaneUiStyle& Style = Host->Style();
  const FShopPalette& P = FShopPalette::Get();
  constexpr float BodyPx = 13.f, BulletColumn = 14.f, LineHeight = 1.35f;
  const FLinearColor& Ink = bBoxed ? P.ErrorListInk : P.ErrorBannerList;
  Rows->ClearChildren();
  for (const cl::view::Text Line : Lines) {
    const TSharedRef<SShopLabel> Words = SShopLabel::Wrapped(Style.Text(BodyPx), Ink, LineHeight);
    Words->Show(Line);
    Rows->AddSlot().AutoHeight().Padding(0.f, Rows->NumSlots() == 0 ? 0.f : 2.f, 0.f, 0.f)[
        SNew(SHorizontalBox) +
        SHorizontalBox::Slot().AutoWidth()[
            SNew(SBox).WidthOverride(BulletColumn)[SNew(STextBlock).Text(FText::FromString(TEXT("•"))).Font(Style.Text(BodyPx)).ColorAndOpacity(Ink)]] +
        SHorizontalBox::Slot().FillWidth(1.f)[Words]];
  }
  SetVisibility(Lines.empty() ? EVisibility::Collapsed : EVisibility::HitTestInvisible);
}
