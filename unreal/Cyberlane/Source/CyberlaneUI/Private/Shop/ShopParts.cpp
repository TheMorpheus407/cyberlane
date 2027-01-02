// The small pieces of the shop (ShopParts.h).
// Design: docs/unreal/modules/ui/shop.md ("What all rows share", "Icons", "Shared control looks").
// Browser reference: packages/client/src/ui/shop.css, shop-controls.css, shop-drawers.css, shop/sheetIcons.ts.
#include "ShopParts.h"

#include "Common/STooltip.h"
#include "CyberlaneUILog.h"
#include "Engine/Texture2D.h"
#include "Framework/Application/SlateApplication.h"
#include "Widgets/Input/SEditableText.h"
#include "Widgets/Layout/SBox.h"

namespace ShopParts {
namespace {

// A CSS line height is a share of the font size; Slate's is a share of the face's own line height (Inter: 1.21 em).
constexpr float FaceLineHeight = 1.21f;
// The sheet's stat atlases: 3 x 3 cells each.
constexpr int32 AtlasCells = 3;
const TCHAR* const FallbackTile = TEXT("utility/15");

bool StartsWith(cl::view::Text Value, cl::view::Text Prefix) {
  return Value.substr(0, Prefix.size()) == Prefix;
}

FCyberlaneControlTone Tone(const FLinearColor& Fill, const FLinearColor& Line, const FLinearColor& Ink) {
  return {Fill, Line, Ink};
}
}  // namespace

float Vw(const FCyberlaneUiContext& Ui, float Min, float Share, float Max) {
  return FCyberlaneUiScale::Clamp(Min, Ui.Scale.Vw(Share), Max);
}

float Vh(const FCyberlaneUiContext& Ui, float Min, float Share, float Max) {
  return FCyberlaneUiScale::Clamp(Min, Ui.Scale.Vh(Share), Max);
}

FText Legible(const FText& Words) {
  // Five signs of the sheet's texts are in none of the faces of the shipped Inter: the small triangles of a toggle
  // (U+25BE, U+25B8), the heavy cross and the two undo arrows. Until the style's family has a face for them, each is
  // shown as the nearest sign Inter has.
  static const TCHAR Missing[] = {TEXT('▾'), TEXT('▸'), TEXT('✕'), TEXT('↶'), TEXT('↷')};
  static const TCHAR Shown[] = {TEXT('▼'), TEXT('▶'), TEXT('×'), TEXT('↺'), TEXT('↻')};
  const FString& Source = Words.ToString();
  int32 First = INDEX_NONE;
  for (int32 Index = 0; Index < Source.Len() && First == INDEX_NONE; ++Index) {
    for (const TCHAR Sign : Missing) {
      if (Source[Index] == Sign) First = Index;
    }
  }
  if (First == INDEX_NONE) return Words;
  FString Result = Source;
  for (int32 Index = First; Index < Result.Len(); ++Index) {
    for (int32 Sign = 0; Sign < UE_ARRAY_COUNT(Missing); ++Sign) {
      if (Result[Index] == Missing[Sign]) Result[Index] = Shown[Sign];
    }
  }
  return FText::FromString(MoveTemp(Result));
}

UTexture2D* Picture(const FString& ContentPath) {
  // The pictures stay for the game's length (ui/tokens.md, UiBrushes: "loaded once at first use and kept alive by a
  // root reference"); a missing one is remembered as missing.
  static TMap<FString, UTexture2D*> Loaded;
  if (UTexture2D** Known = Loaded.Find(ContentPath)) return *Known;
  UTexture2D* Texture = LoadObject<UTexture2D>(nullptr, *ContentPath, nullptr, LOAD_NoWarn | LOAD_Quiet);
  if (Texture) {
    Texture->AddToRoot();
  } else {
    UE_LOG(LogCyberlaneUI, Warning, TEXT("CYBERLANE asset missing: %s"), *ContentPath);
  }
  Loaded.Add(ContentPath, Texture);
  return Texture;
}

int32 PaintBox(const ShopPaint::FPaint& Paint, const FSlateRect& Rect, const FShopBoxLook& Look) {
  ShopPaint::FPaint Layer = Paint;
  const float Radius = Look.Radii.X;
  if (Look.Shadow) ShopPaint::Glow(Layer, Rect, *Look.Shadow, Radius);
  if (Look.Glow) ShopPaint::Glow(Layer, Rect, *Look.Glow, Radius);
  ++Layer.Layer;
  if (Look.Gradient) {
    ShopPaint::Gradient(Layer, Rect, *Look.Gradient, Radius);
  } else {
    ShopPaint::Box(Layer, Rect, Look.Fill, FLinearColor::Transparent, 0.f, Look.Radii);
  }
  ++Layer.Layer;
  const float Width = Rect.GetSize().X;
  if (Look.TopLine.A > 0.f) ShopPaint::HLine(Layer, Rect.Left + Radius, Rect.Top, Width - 2.f * Radius, Look.TopLine);
  if (Look.BottomLine.A > 0.f) ShopPaint::HLine(Layer, Rect.Left, Rect.Bottom - 1.f, Width, Look.BottomLine);
  if (Look.LeftLine.A > 0.f) ShopPaint::VLine(Layer, Rect.Left, Rect.Top, Rect.GetSize().Y, Look.LeftLine, Look.LeftLineWidth);
  if (Look.bDashedBorder) {
    ShopPaint::Dashed(Layer, Rect, Look.Border);
  } else {
    ShopPaint::Box(Layer, Rect, FLinearColor::Transparent, Look.Border, Look.BorderWidth, Look.Radii);
  }
  return Layer.Layer + 1;
}

FShopButtonLook EditorLinkLook(const FCyberlaneUiContext& Ui) {
  const FCyberlaneUiStyle& S = *Ui.Style;
  const FShopPalette& P = FShopPalette::Get();
  FShopButtonLook Look;
  Look.Normal = Tone(P.Inset, P.Line, S.CInk2);
  Look.Hovered = Tone(S.HudRaised, S.TerminalBlue, S.CInk);
  Look.Disabled = Tone(FLinearColor::Transparent, S.CLine, S.CInk3);
  Look.Selected = Look.Normal;
  Look.Radius = 3.f;
  Look.Padding = FMargin(10.f, 0.f);
  Look.MinSize = FVector2D(0., Vw(Ui, 24.f, 1.9f, 30.f));
  Look.Font = S.Text(Vw(Ui, 11.f, 0.74f, 12.f), 650);
  return Look;
}

FShopButtonLook TextLinkLook(const FCyberlaneUiContext& Ui, bool bSubtle, float MinHeight, float PaddingX, float FontPx) {
  const FCyberlaneUiStyle& S = *Ui.Style;
  const FShopPalette& P = FShopPalette::Get();
  const FLinearColor Clear = FLinearColor::Transparent;
  FShopButtonLook Look;
  Look.Normal = Tone(Clear, Clear, bSubtle ? S.CInk2 : S.CAccent);
  Look.Hovered = Tone(P.RowHover, Clear, S.CInk);
  Look.Disabled = Tone(Clear, Clear, S.CInk3);
  Look.Selected = Look.Normal;
  Look.Radius = 2.f;
  Look.Padding = FMargin(PaddingX, 0.f);
  Look.MinSize = FVector2D(0., MinHeight);
  Look.Font = S.Text(FontPx, 650);
  return Look;
}

FShopButtonLook BoxedActionLook(const FCyberlaneUiContext& Ui, bool bPositive) {
  const FCyberlaneUiStyle& S = *Ui.Style;
  const FShopPalette& P = FShopPalette::Get();
  FShopButtonLook Look;
  Look.Normal = Tone(P.Inset, bPositive ? P.PositiveBorder : P.Line, bPositive ? S.COk : S.CInk2);
  Look.Hovered = Tone(P.Inset, S.TerminalBlue, S.CInk);
  Look.Disabled = Tone(P.Inset, P.Line, S.CInk3);
  Look.Selected = Look.Normal;
  Look.Radius = 2.f;
  Look.Padding = FMargin(7.f, 0.f);
  Look.MinSize = FVector2D(0., 20.);
  Look.Font = S.Text(10.5f, 650);
  return Look;
}

FShopButtonLook ChipLook(const FCyberlaneUiContext& Ui) {
  const FCyberlaneUiStyle& S = *Ui.Style;
  const FShopPalette& P = FShopPalette::Get();
  FShopButtonLook Look;
  Look.Normal = Tone(P.Inset, P.Line, S.CInk2);
  Look.Hovered = Tone(P.Inset, S.TerminalBlue, S.CInk);
  Look.Disabled = Look.Normal;
  Look.Selected = Tone(P.ChipSelectedFill, P.RimHi, S.CInk);
  Look.SelectedGlow = &P.ChipGlow;
  Look.Radius = 2.f;
  Look.Padding = FMargin(6.f, 1.f);
  Look.MinSize = FVector2D(0., 18.);
  Look.Font = S.Text(Vw(Ui, 9.f, 0.62f, 10.5f), 650);
  return Look;
}

FShopButtonLook GlyphLook(const FCyberlaneUiContext& Ui, float Side, float GlyphPx, const FLinearColor& Ink, const FLinearColor& HoveredInk) {
  const FLinearColor Clear = FLinearColor::Transparent;
  FShopButtonLook Look;
  Look.Normal = Tone(Clear, Clear, Ink);
  Look.Hovered = Tone(Clear, Clear, HoveredInk);
  Look.Disabled = Tone(Clear, Clear, Ui.Style->CInk3);
  Look.Selected = Look.Normal;
  Look.MinSize = FVector2D(Side, Side);
  Look.Font = Ui.Style->Text(GlyphPx);
  return Look;
}

}  // namespace ShopParts

// ---- SShopLabel

TSharedRef<SShopLabel> SShopLabel::Line(const FSlateFontInfo& Font, const FLinearColor& Colour) {
  return SNew(SShopLabel).Font(Font).ColorAndOpacity(Colour).OverflowPolicy(ETextOverflowPolicy::Ellipsis);
}

TSharedRef<SShopLabel> SShopLabel::Wrapped(const FSlateFontInfo& Font, const FLinearColor& Colour, float LineHeight) {
  return SNew(SShopLabel).Font(Font).ColorAndOpacity(Colour).AutoWrapText(true).LineHeightPercentage(LineHeight / ShopParts::FaceLineHeight);
}

void SShopLabel::Show(cl::view::Text Value) {
  const bool bUpper = GetTransformPolicyImpl() == ETextTransformPolicy::ToUpper;
  if (!Kept.Set(Value) && bUpper == bShownUpper) return;
  bShownUpper = bUpper;
  const FText Words = ShopParts::Legible(Kept.Get());
  SetText(bUpper ? CyberlaneUiText::Upper(Words) : Words);
  if (bCollapseWhenEmpty) SetVisibility(Value.empty() ? EVisibility::Collapsed : EVisibility::Visible);
}

void SShopLabel::ShowTip(cl::view::Text Value) {
  if (KeptTip.Set(Value)) CyberlaneTooltip::SetText(*this, KeptTip.Get());
}

// ---- SShopBox

void SShopBox::Construct(const FArguments& InArgs) {
  Look = InArgs._Look;
  ChildSlot.Padding(InArgs._Padding).HAlign(InArgs._HAlign).VAlign(InArgs._VAlign)[InArgs._Content.Widget];
}

void SShopBox::SetLook(const FShopBoxLook& InLook) {
  Look = InLook;
  Invalidate(EInvalidateWidgetReason::Paint);
}

void SShopBox::SetContent(const TSharedRef<SWidget>& InContent) {
  ChildSlot[InContent];
}

int32 SShopBox::OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect, FSlateWindowElementList& OutDrawElements,
                        int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const {
  const ShopPaint::FPaint Paint{OutDrawElements, LayerId, AllottedGeometry, InWidgetStyle.GetColorAndOpacityTint().A};
  const int32 ContentLayer = ShopParts::PaintBox(Paint, ShopPaint::Whole(AllottedGeometry), Look);
  return SCompoundWidget::OnPaint(Args, AllottedGeometry, MyCullingRect, OutDrawElements, ContentLayer, InWidgetStyle, bParentEnabled);
}

// ---- SShopButton

void SShopButton::Construct(const FArguments& InArgs) {
  // The look first: the base asks for the first tone while it is constructed.
  Look = InArgs._Look;
  ConstructControl(InArgs._Context, InArgs._IsFocusable);
  OnClicked = InArgs._OnClicked;
  TSharedRef<SWidget> Content = InArgs._Content.Widget;
  if (Content == SNullWidget::NullWidget) {
    Content = SAssignNew(Label, STextBlock)
                  .Text(ShopParts::Legible(InArgs._Text))
                  .Font(Look.Font)
                  .ColorAndOpacity(FSlateColor::UseForeground())
                  .OverflowPolicy(ETextOverflowPolicy::Ellipsis);
    if (InArgs._MaxTextWidth > 0.f) Content = SNew(SBox).MaxDesiredWidth(InArgs._MaxTextWidth)[Content];
  }
  ChildSlot[SNew(SBox).MinDesiredWidth(Look.MinSize.X).MinDesiredHeight(Look.MinSize.Y).Padding(Look.Padding).HAlign(Look.Align).VAlign(VAlign_Center)[Content]];
}

void SShopButton::SetText(const FText& InText) {
  if (Label) Label->SetText(ShopParts::Legible(InText));
}

void SShopButton::Show(cl::view::Text Value) {
  if (Kept.Set(Value)) SetText(Kept.Get());
}

void SShopButton::ShowTip(cl::view::Text Value) {
  if (KeptTip.Set(Value)) CyberlaneTooltip::SetText(*this, KeptTip.Get());
}

void SShopButton::SetIsSelected(bool bInSelected) {
  if (bSelected == bInSelected) return;
  bSelected = bInSelected;
  Restyle();
}

void SShopButton::SetLook(const FShopButtonLook& InLook) {
  Look = InLook;
  if (Label) Label->SetFont(Look.Font);
  Restyle();
}

FCyberlaneControlTone SShopButton::ToneOf(const FCyberlaneControlState& State) const {
  if (!State.bEnabled) return Look.Disabled;
  // Selected outweighs hover: the open pill and the chosen chip keep their look under the pointer.
  if (bSelected) return Look.Selected;
  return State.bHovered ? Look.Hovered : Look.Normal;
}

void SShopButton::OnActivated() {
  OnClicked.ExecuteIfBound();
}

int32 SShopButton::PaintFace(const CyberlaneUiBrushes::FPaint& Paint, const FCyberlaneControlTone& Tone, const FCyberlaneControlState& State) const {
  const FSlateRect Rect = ShopPaint::Whole(Paint.Geometry);
  ShopPaint::FPaint Layer = Paint;
  if (State.bEnabled && bSelected && Look.SelectedGlow) ShopPaint::Glow(Layer, Rect, *Look.SelectedGlow, Look.Radius);
  if (State.bEnabled && !bSelected && State.bHovered && Look.HoveredGlow) ShopPaint::Glow(Layer, Rect, *Look.HoveredGlow, Look.Radius);
  ++Layer.Layer;
  if (Look.NormalGradient && State.bEnabled) {
    ShopPaint::Gradient(Layer, Rect, *Look.NormalGradient, Look.Radius);
    ++Layer.Layer;
    if (Look.bTerminalEdge) CyberlaneUiBrushes::TerminalEdge(Layer);
    ShopPaint::Box(Layer, Rect, FLinearColor::Transparent, Tone.Line, 1.f, Look.Radius);
  } else {
    ShopPaint::Box(Layer, Rect, Tone.Fill, Tone.Line, 1.f, Look.Radius);
  }
  if (Look.bUnderlined && Label) {
    const FVector2D Size = Rect.GetSize();
    ShopPaint::HLine(Layer, Look.Padding.Left, Size.Y - 2.f, Size.X - Look.Padding.Left - Look.Padding.Right, Tone.Ink);
  }
  return Layer.Layer;
}

// ---- SShopIcon

void SShopIcon::Construct(const FArguments& InArgs) {
  Context = InArgs._Context;
  Size = InArgs._Size;
  Frame = InArgs._Frame;
  SetCanTick(false);
}

void SShopIcon::Show(cl::view::Text Icon, cl::view::Text Tint) {
  if (bShown && ShownIcon == Icon && ShownTint == Tint) return;
  bShown = true;
  ShownIcon.assign(Icon);
  ShownTint.assign(Tint);
  Tile = {};
  bImage = false;
  Image = FSlateBrush();
  if (ShopParts::StartsWith(Icon, "tile:")) {
    // In a stat's circle a Program tile is drawn as the picture of its own (/Game/Icons/round16/tiles/<set>/<nn>),
    // so that the circle cuts it as it cuts an atlas cell (ui/shop.md, Icons: "drawn in the same circle, scaled to
    // cover"); a stat's tile is never tinted. Anywhere else the tile atlas draws it, tinted.
    FString Set, Number;
    UTexture2D* Own = nullptr;
    if (Frame == EShopIconFrame::Stat && CyberlaneUiText::String(Icon.substr(5)).Split(TEXT("/"), &Set, &Number)) {
      Own = ShopParts::Picture(FString::Printf(TEXT("/Game/Icons/round16/tiles/%s/%s.%s"), *Set, *Number, *Number));
    }
    if (Own) {
      Image.SetResourceObject(Own);
      bImage = true;
    } else {
      Tile = CyberlaneProgramIcon::Find(Icon, Tint);
    }
  } else if (ShopParts::StartsWith(Icon, "shop:")) {
    const FString Name = CyberlaneUiText::String(Icon.substr(5));
    if (UTexture2D* Texture = ShopParts::Picture(FString::Printf(TEXT("/Game/Icons/shop/%s.%s"), *Name, *Name))) {
      Image.SetResourceObject(Texture);
      bImage = true;
    } else {
      Tile = CyberlaneProgramIcon::Find(cl::view::Text(TCHAR_TO_UTF8(ShopParts::FallbackTile)), {});
    }
  } else if (ShopParts::StartsWith(Icon, "atlas:")) {
    // "atlas:<sheet>:<col>-<row>": sheet `base` is stats.webp, `extra` is stats-extra.webp.
    const cl::view::Text Rest = Icon.substr(6);
    const size_t Colon = Rest.find(':');
    const size_t Dash = Rest.find('-', Colon == cl::view::Text::npos ? 0 : Colon);
    if (Colon != cl::view::Text::npos && Dash != cl::view::Text::npos && Dash + 1 < Rest.size()) {
      const bool bExtra = Rest.substr(0, Colon) == "extra";
      const int32 Column = FMath::Clamp(Rest[Colon + 1] - '0', 0, ShopParts::AtlasCells - 1);
      const int32 Row = FMath::Clamp(Rest[Dash + 1] - '0', 0, ShopParts::AtlasCells - 1);
      if (UTexture2D* Texture = ShopParts::Picture(bExtra ? TEXT("/Game/UI/Gen/stats_extra.stats_extra") : TEXT("/Game/UI/Gen/stats.stats"))) {
        const float Cell = 1.f / ShopParts::AtlasCells;
        Image.SetResourceObject(Texture);
        Image.SetUVRegion(FBox2f(FVector2f(Column * Cell, Row * Cell), FVector2f((Column + 1) * Cell, (Row + 1) * Cell)));
        bImage = true;
      }
    }
  }
  if (bImage && Frame == EShopIconFrame::Stat) {
    // The cell scaled into the circle: the engine's rounded box masks the picture.
    Image.DrawAs = ESlateBrushDrawType::RoundedBox;
    Image.OutlineSettings = FSlateBrushOutlineSettings(Size * 0.5f, FLinearColor::Transparent, 0.f);
  }
  Invalidate(EInvalidateWidgetReason::Paint);
}

FVector2D SShopIcon::ComputeDesiredSize(float) const {
  return FVector2D(Size, Size);
}

int32 SShopIcon::OnPaint(const FPaintArgs&, const FGeometry& AllottedGeometry, const FSlateRect&, FSlateWindowElementList& OutDrawElements, int32 LayerId,
                         const FWidgetStyle& InWidgetStyle, bool) const {
  const FShopPalette& P = FShopPalette::Get();
  const float Opacity = InWidgetStyle.GetColorAndOpacityTint().A;
  ShopPaint::FPaint Paint{OutDrawElements, LayerId, AllottedGeometry, Opacity};
  const FSlateRect Rect = ShopPaint::Whole(AllottedGeometry);
  float Radius = 0.f;
  FLinearColor Rim = FLinearColor::Transparent;
  switch (Frame) {
    case EShopIconFrame::Stat:
      Radius = Size * 0.5f;
      Rim = P.Rim;
      ShopPaint::Glow(Paint, Rect, P.IconGlow, Radius);
      break;
    case EShopIconFrame::Art:
      Radius = 4.f;
      Rim = P.RimHi;
      ShopPaint::Glow(Paint, Rect, P.ArtGlow, Radius);
      ++Paint.Layer;
      ShopPaint::Box(Paint, Rect, P.Inset, FLinearColor::Transparent, 0.f, Radius);
      break;
    case EShopIconFrame::Sub:
      Radius = 3.f;
      Rim = P.Line;
      break;
    case EShopIconFrame::Family:
      Radius = 2.f;
      Rim = P.Line;
      break;
    case EShopIconFrame::Plain:
      break;
  }
  ++Paint.Layer;
  if (bImage) {
    FSlateDrawElement::MakeBox(OutDrawElements, Paint.Layer, AllottedGeometry.ToPaintGeometry(), &Image, ESlateDrawEffect::None,
                               FLinearColor(1.f, 1.f, 1.f, Opacity));
  } else if (Tile.Index != INDEX_NONE) {
    CyberlaneProgramIcon::Paint(Paint, Tile);
  }
  ++Paint.Layer;
  ShopPaint::Box(Paint, Rect, FLinearColor::Transparent, Rim, 1.f, Radius);
  return Paint.Layer;
}

// ---- SShopCoin

void SShopCoin::Construct(const FArguments& InArgs) {
  Size = InArgs._Size;
  SetCanTick(false);
  if (UTexture2D* Texture = ShopParts::Picture(TEXT("/Game/UI/Gen/credit.credit"))) Image.SetResourceObject(Texture);
}

FVector2D SShopCoin::ComputeDesiredSize(float) const {
  return FVector2D(Size, Size);
}

int32 SShopCoin::OnPaint(const FPaintArgs&, const FGeometry& AllottedGeometry, const FSlateRect&, FSlateWindowElementList& OutDrawElements, int32 LayerId,
                         const FWidgetStyle& InWidgetStyle, bool) const {
  if (!Image.GetResourceObject()) return LayerId;
  // A dimmed price dims its coin: saturation 0.25, brightness 0.68 (the engine's disabled effect takes the colour
  // out; the tint gives the brightness).
  constexpr float DimmedBrightness = 0.68f;
  const float Opacity = InWidgetStyle.GetColorAndOpacityTint().A;
  const float Light = bDimmed ? DimmedBrightness : 1.f;
  FSlateDrawElement::MakeBox(OutDrawElements, LayerId, AllottedGeometry.ToPaintGeometry(), &Image,
                             bDimmed ? ESlateDrawEffect::DisabledEffect : ESlateDrawEffect::None, FLinearColor(Light, Light, Light, Opacity));
  return LayerId;
}

// ---- SShopChevron

void SShopChevron::Construct(const FArguments& InArgs) {
  Context = InArgs._Context;
  SetCanTick(false);
}

void SShopChevron::SetIsOpen(bool bInOpen) {
  if (bSet && bOpen == bInOpen) return;
  // The first state is shown as it is; a change turns over 110 ms.
  TurnedAt = bSet ? FSlateApplication::Get().GetCurrentTime() : 0.;
  bOpen = bInOpen;
  bSet = true;
  Invalidate(EInvalidateWidgetReason::Paint);
}

FVector2D SShopChevron::ComputeDesiredSize(float) const {
  constexpr float Side = 10.f;
  return FVector2D(Side, Side);
}

int32 SShopChevron::OnPaint(const FPaintArgs&, const FGeometry& AllottedGeometry, const FSlateRect&, FSlateWindowElementList& OutDrawElements, int32 LayerId,
                            const FWidgetStyle& InWidgetStyle, bool) const {
  constexpr double TurnSeconds = 0.11;
  constexpr double HalfBase = 3.2, Reach = 2.8;
  const double Since = FSlateApplication::Get().GetCurrentTime() - TurnedAt;
  const float Progress = Context->Style->Ease(static_cast<float>(FMath::Clamp(Since / TurnSeconds, 0., 1.)));
  const double Angle = HALF_PI * (bOpen ? Progress : 1.f - Progress);
  const FVector2D Middle = AllottedGeometry.GetLocalSize() * 0.5;
  const FVector2D Shape[] = {{-Reach, -HalfBase}, {Reach, 0.}, {-Reach, HalfBase}};
  FVector2D Points[3];
  for (int32 I = 0; I < 3; ++I) Points[I] = Middle + Shape[I].GetRotated(FMath::RadiansToDegrees(Angle));
  return CyberlaneUiBrushes::Polygon({OutDrawElements, LayerId, AllottedGeometry, InWidgetStyle.GetColorAndOpacityTint().A}, Points, Context->Style->CAccent);
}

// ---- SShopField

void SShopField::Construct(const FArguments& InArgs) {
  Context = InArgs._Context;
  Radius = InArgs._Radius;
  Fill = InArgs._Fill;
  Border = InArgs._Border;
  FocusedBorder = InArgs._FocusedBorder;
  FocusedRing = InArgs._FocusedRing;
  OnTextChanged = InArgs._OnTextChanged;
  OnEscape = InArgs._OnEscape;
  OnArrowDown = InArgs._OnArrowDown;
  const FCyberlaneUiStyle& Style = *Context->Style;
  ChildSlot[SNew(SBox).MinDesiredHeight(InArgs._MinHeight).Padding(InArgs._Padding).VAlign(VAlign_Center)[
      SAssignNew(Line, SEditableText)
          .Font(Style.Text(InArgs._FontPx))
          .ColorAndOpacity(Style.CInk)
          .HintText(InArgs._HintText)
          .ClearKeyboardFocusOnCommit(false)
          .SelectAllTextWhenFocused(false)
          .OnTextChanged(this, &SShopField::HandleChanged)]];
}

void SShopField::Show(cl::view::Text Value) {
  const FString Text = CyberlaneUiText::String(Value);
  if (Line->GetText().ToString() == Text) return;
  TGuardValue<bool> Guard(bSetting, true);
  Line->SetText(FText::FromString(Text));
}

void SShopField::SetHint(cl::view::Text Value) {
  if (KeptHint.Set(Value)) Line->SetHintText(KeptHint.Get());
}

void SShopField::TakeFocus(bool bSelectAll) {
  FSlateApplication::Get().SetKeyboardFocus(Line, EFocusCause::SetDirectly);
  if (bSelectAll) Line->SelectAllText();
}

bool SShopField::HasFocus() const {
  return Line->HasKeyboardFocus();
}

bool SShopField::IsEmpty() const {
  return Line->GetText().IsEmpty();
}

void SShopField::HandleChanged(const FText& NewText) {
  if (!bSetting) OnTextChanged.ExecuteIfBound(NewText.ToString());
}

int32 SShopField::OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect, FSlateWindowElementList& OutDrawElements,
                          int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const {
  const ShopPaint::FPaint Paint{OutDrawElements, LayerId, AllottedGeometry, InWidgetStyle.GetColorAndOpacityTint().A};
  const FSlateRect Rect = ShopPaint::Whole(AllottedGeometry);
  const bool bFocused = Line->HasKeyboardFocus();
  if (bFocused && FocusedRing.A > 0.f) ShopPaint::Box(Paint, Rect.ExtendBy(1.f), FLinearColor::Transparent, FocusedRing, 1.f, Radius + 1.f);
  ShopPaint::Box(Paint, Rect, Fill, bFocused ? FocusedBorder : Border, 1.f, Radius);
  return SCompoundWidget::OnPaint(Args, AllottedGeometry, MyCullingRect, OutDrawElements, LayerId + 1, InWidgetStyle, bParentEnabled);
}

FReply SShopField::OnPreviewKeyDown(const FGeometry&, const FKeyEvent& Event) {
  // Before the editable text sees them: Escape and Arrow Down belong to the field's owner.
  if (!Line->HasKeyboardFocus()) return FReply::Unhandled();
  if (Event.GetKey() == EKeys::Escape && OnEscape.IsBound()) {
    OnEscape.Execute();
    return FReply::Handled();
  }
  if (Event.GetKey() == EKeys::Down && OnArrowDown.IsBound()) {
    OnArrowDown.Execute();
    return FReply::Handled();
  }
  return FReply::Unhandled();
}

FReply SShopField::OnKeyDown(const FGeometry&, const FKeyEvent&) {
  // What the editable text did not take ends here: no key typed into a field reaches the game.
  return Line->HasKeyboardFocus() ? FReply::Handled() : FReply::Unhandled();
}

FReply SShopField::OnKeyUp(const FGeometry&, const FKeyEvent&) {
  return Line->HasKeyboardFocus() ? FReply::Handled() : FReply::Unhandled();
}

FReply SShopField::OnMouseButtonDown(const FGeometry&, const FPointerEvent& Event) {
  // A press on the padding around the text focuses the field; no button on it is a move order.
  if (Event.GetEffectingButton() == EKeys::LeftMouseButton) TakeFocus(false);
  return FReply::Handled();
}
