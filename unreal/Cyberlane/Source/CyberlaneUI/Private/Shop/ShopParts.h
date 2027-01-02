// The small pieces every file of Private/Shop is made of: a line of the view's text, a box with the shop's
// surfaces, a button with the shop's looks, the pictures (stat cells, tiles, the coin), the shop's text field.
// Design: docs/unreal/modules/ui/shop.md ("What all rows share", "Icons", the looks named in its sections).
// Browser reference: packages/client/src/ui/shop.css, shop-controls.css, shop-drawers.css, shop/sheetIcons.ts.
#pragma once

#include "CoreMinimal.h"
#include "Common/SControl.h"
#include "Common/SProgramIcon.h"
#include "Common/UiText.h"
#include "CyberlaneUiContext.h"
#include "ShopPaint.h"
#include "Widgets/DeclarativeSyntaxSupport.h"
#include "Widgets/SLeafWidget.h"
#include "Widgets/Text/STextBlock.h"
#include "client/view/shop.h"

class SEditableText;

namespace ShopParts {
/** The sheet's fluid sizes: clamp(Min, Share percent of the viewport's width or height, Max) in Slate units. */
float Vw(const FCyberlaneUiContext& Ui, float Min, float Share, float Max);
float Vh(const FCyberlaneUiContext& Ui, float Min, float Share, float Max);
/** The view's text as the bytes an intent carries. */
inline std::string Bytes(cl::view::Text Value) {
  return std::string(Value);
}
/** A picture of the interface by its content path ("/Game/UI/Gen/stats"), loaded at the first call for the path and
    kept for the game's length by a root reference; null (and one log line) when the asset is missing. Never called
    while painting. */
class UTexture2D* Picture(const FString& ContentPath);
/** A text with the signs the shipped text face lacks replaced by the nearest it has (see the body; a stopgap until
    the style's font family covers them). Returns the text itself when it has none of them. */
FText Legible(const FText& Words);
}  // namespace ShopParts

/** One text of the view on the screen. `Show` converts and lays out only when the bytes changed, so a row calls it
    in every update. One line cut with an ellipsis unless made with Wrapped. A label made with TransformPolicy ToUpper
    gets its capitals in Show, by the language's rule (the engine's policy alone knows none). */
class SShopLabel : public STextBlock {
public:
  /** A label of one line. */
  static TSharedRef<SShopLabel> Line(const FSlateFontInfo& Font, const FLinearColor& Colour);
  /** A label that wraps at its box's width, with the CSS line height as a share of the font size. */
  static TSharedRef<SShopLabel> Wrapped(const FSlateFontInfo& Font, const FLinearColor& Colour, float LineHeight);
  void Show(cl::view::Text Value);
  /** The widget's tooltip from the view (empty: none). */
  void ShowTip(cl::view::Text Value);
  /** Collapsed while the shown text is empty. */
  void CollapseWhenEmpty(bool bCollapse) { bCollapseWhenEmpty = bCollapse; }

private:
  CyberlaneUiText::FKept Kept, KeptTip;
  bool bCollapseWhenEmpty = false;
  bool bShownUpper = false;
};

/** How a box of the shop is painted, back to front: glows, the fill (a colour or a gradient), inner lines, border. */
struct FShopBoxLook {
  FLinearColor Fill = FLinearColor::Transparent;
  /** In place of Fill; points into the palette or the style. */
  const FCyberlaneUiGradient* Gradient = nullptr;
  FLinearColor Border = FLinearColor::Transparent;
  float BorderWidth = 1.f;
  /** Corner radii: top left, top right, bottom right, bottom left. */
  FVector4 Radii = FVector4(0., 0., 0., 0.);
  const FCyberlaneUiShadow* Glow = nullptr;
  const FCyberlaneUiShadow* Shadow = nullptr;
  /** Hairlines inside the box's edge: CSS `border-top`, `border-bottom`, `border-left` or an inset line. */
  FLinearColor TopLine = FLinearColor::Transparent;
  FLinearColor BottomLine = FLinearColor::Transparent;
  FLinearColor LeftLine = FLinearColor::Transparent;
  float LeftLineWidth = 1.f;
  bool bDashedBorder = false;

  FShopBoxLook& Round(float Radius) {
    Radii = FVector4(Radius, Radius, Radius, Radius);
    return *this;
  }
};

namespace ShopParts {
/** Paints a look into Rect; returns the layer the content goes on. */
int32 PaintBox(const ShopPaint::FPaint& Paint, const FSlateRect& Rect, const FShopBoxLook& Look);
}

/** A container with a look and a padding. It takes no pointer events of its own. */
class SShopBox : public SCompoundWidget {
public:
  SLATE_BEGIN_ARGS(SShopBox) : _Padding(0.f), _HAlign(HAlign_Fill), _VAlign(VAlign_Fill) {}
  SLATE_ARGUMENT(FShopBoxLook, Look)
  SLATE_ARGUMENT(FMargin, Padding)
  SLATE_ARGUMENT(EHorizontalAlignment, HAlign)
  SLATE_ARGUMENT(EVerticalAlignment, VAlign)
  SLATE_DEFAULT_SLOT(FArguments, Content)
  SLATE_END_ARGS()

  void Construct(const FArguments& InArgs);
  void SetLook(const FShopBoxLook& InLook);
  const FShopBoxLook& GetLook() const { return Look; }
  void SetContent(const TSharedRef<SWidget>& InContent);

private:
  virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect, FSlateWindowElementList& OutDrawElements,
                        int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;
  FShopBoxLook Look;
};

/** The states of one of the shop's buttons and what does not change between them. */
struct FShopButtonLook {
  FCyberlaneControlTone Normal, Hovered, Disabled;
  /** While selected (an open pill, the chosen chip, an open toggle), also under the pointer. */
  FCyberlaneControlTone Selected;
  /** A gradient in place of the normal fill (the close button's terminal cell). */
  const FCyberlaneUiGradient* NormalGradient = nullptr;
  const FCyberlaneUiShadow* HoveredGlow = nullptr;
  const FCyberlaneUiShadow* SelectedGlow = nullptr;
  bool bTerminalEdge = false;
  bool bUnderlined = false;
  float Radius = 0.f;
  FMargin Padding = FMargin(0.f);
  FVector2D MinSize = FVector2D::ZeroVector;
  FSlateFontInfo Font;
  EHorizontalAlignment Align = HAlign_Center;
};

namespace ShopParts {
/** The looks several files share (ui/shop.md): the top bar's editor-link button, a text link (`+ add effect`; subtle:
    `+ tuning`), the boxed action (`Editor ›`; positive: `Sell +200`), a family chip, a button of glyph only (`×`). */
FShopButtonLook EditorLinkLook(const FCyberlaneUiContext& Ui);
FShopButtonLook TextLinkLook(const FCyberlaneUiContext& Ui, bool bSubtle, float MinHeight, float PaddingX, float FontPx);
FShopButtonLook BoxedActionLook(const FCyberlaneUiContext& Ui, bool bPositive);
FShopButtonLook ChipLook(const FCyberlaneUiContext& Ui);
FShopButtonLook GlyphLook(const FCyberlaneUiContext& Ui, float Side, float GlyphPx, const FLinearColor& Ink, const FLinearColor& HoveredInk);
}  // namespace ShopParts

/** One button in a look of the shop: a line of text, or the caller's content over the painted face. */
class SShopButton : public SCyberlaneControl {
public:
  SLATE_BEGIN_ARGS(SShopButton) : _Context(nullptr), _IsFocusable(true), _MaxTextWidth(0.f) {}
  SLATE_ARGUMENT(const FCyberlaneUiContext*, Context)
  SLATE_ARGUMENT(FShopButtonLook, Look)
  SLATE_ARGUMENT(FText, Text)
  SLATE_ARGUMENT(bool, IsFocusable)
  /** The widest the text may get before it is cut with an ellipsis; 0 for no limit. */
  SLATE_ARGUMENT(float, MaxTextWidth)
  SLATE_EVENT(FSimpleDelegate, OnClicked)
  /** Content in place of the text; it paints in its own colours. */
  SLATE_DEFAULT_SLOT(FArguments, Content)
  SLATE_END_ARGS()

  void Construct(const FArguments& InArgs);
  void SetText(const FText& InText);
  /** The label from the view; converts only when the bytes changed. */
  void Show(cl::view::Text Value);
  void ShowTip(cl::view::Text Value);
  void SetIsSelected(bool bInSelected);
  bool IsSelected() const { return bSelected; }
  void SetLook(const FShopButtonLook& InLook);

private:
  virtual FCyberlaneControlTone ToneOf(const FCyberlaneControlState& State) const override;
  virtual void OnActivated() override;
  virtual int32 PaintFace(const CyberlaneUiBrushes::FPaint& Paint, const FCyberlaneControlTone& Tone, const FCyberlaneControlState& State) const override;
  /** The sheet's ring inside the shop: 2 px, drawn 2 px inside the element. */
  virtual FCyberlaneFocusRing FocusRing() const override { return {2.f, -4.f}; }
  virtual bool ShiftsWhenPressed() const override { return false; }

  FShopButtonLook Look;
  bool bSelected = false;
  FSimpleDelegate OnClicked;
  TSharedPtr<STextBlock> Label;
  CyberlaneUiText::FKept Kept, KeptTip;
};

/** Where a picture stands, which decides its frame (ui/shop.md, "Where tiles are drawn and at which size"). */
enum class EShopIconFrame : uint8 {
  /** A stat or section icon: a circle with a 1 px rim and a soft glow. */
  Stat,
  /** Program icon: radius 4, 1 px bright rim, the inset fill behind, a glow. */
  Art,
  /** A sub tile, a selector's tile: radius 3, 1 px line. */
  Sub,
  /** A family heading's tile: radius 2, 1 px line. */
  Family,
  /** The picture alone (the editor's list). */
  Plain
};

/**
 * One picture by the view's icon id: "atlas:<sheet>:<col>-<row>" (a cell of the stat atlases, sheet `base` or
 * `extra`), "tile:<set>/<nn>" (a Program tile, tinted by the row's damage type), "shop:<name>" (a shop tile, never
 * tinted; a missing one shows the fallback tile), or empty (the frame alone). Square, of the side it was made with.
 */
class SShopIcon : public SLeafWidget {
public:
  SLATE_BEGIN_ARGS(SShopIcon) : _Context(nullptr), _Size(0.f), _Frame(EShopIconFrame::Sub) {}
  SLATE_ARGUMENT(const FCyberlaneUiContext*, Context)
  SLATE_ARGUMENT(float, Size)
  SLATE_ARGUMENT(EShopIconFrame, Frame)
  SLATE_END_ARGS()

  void Construct(const FArguments& InArgs);
  void Show(cl::view::Text Icon, cl::view::Text Tint = {});

private:
  virtual FVector2D ComputeDesiredSize(float LayoutScaleMultiplier) const override;
  virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect, FSlateWindowElementList& OutDrawElements,
                        int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;

  const FCyberlaneUiContext* Context = nullptr;
  float Size = 0.f;
  EShopIconFrame Frame = EShopIconFrame::Sub;
  std::string ShownIcon, ShownTint;
  bool bShown = false;
  /** A Program tile (also the fallback for a missing shop tile); Index is INDEX_NONE for another kind of picture. */
  CyberlaneProgramIcon::FTile Tile;
  /** An atlas cell or a shop tile: the brush holds the rooted texture and the cell's part of it. */
  FSlateBrush Image;
  bool bImage = false;
};

/** The Credit coin (art/ui/gen/credit.webp), contained and centred in a square; dimmed with a dimmed price. */
class SShopCoin : public SLeafWidget {
public:
  SLATE_BEGIN_ARGS(SShopCoin) : _Size(0.f) {}
  SLATE_ARGUMENT(float, Size)
  SLATE_END_ARGS()

  void Construct(const FArguments& InArgs);
  void SetIsDimmed(bool bInDimmed) { bDimmed = bInDimmed; }

private:
  virtual FVector2D ComputeDesiredSize(float LayoutScaleMultiplier) const override;
  virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect, FSlateWindowElementList& OutDrawElements,
                        int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;
  float Size = 0.f;
  bool bDimmed = false;
  FSlateBrush Image;
};

/** The chevron `▸` of a row that opens: accent, 10 px; turned a quarter clockwise while open, over 110 ms. */
class SShopChevron : public SLeafWidget {
public:
  SLATE_BEGIN_ARGS(SShopChevron) : _Context(nullptr) {}
  SLATE_ARGUMENT(const FCyberlaneUiContext*, Context)
  SLATE_END_ARGS()

  void Construct(const FArguments& InArgs);
  void SetIsOpen(bool bInOpen);

private:
  virtual FVector2D ComputeDesiredSize(float LayoutScaleMultiplier) const override;
  virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect, FSlateWindowElementList& OutDrawElements,
                        int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;
  const FCyberlaneUiContext* Context = nullptr;
  bool bOpen = false;
  bool bSet = false;
  double TurnedAt = 0.;
};

DECLARE_DELEGATE_OneParam(FOnShopFieldChanged, const FString&);

/**
 * A text field in the shop's look (the top bar's filter, a list's own search box). While it has the focus every key
 * typed is its text and no key reaches the game. Two keys are told to its owner in place of being handled here:
 * Escape (the shop closes; kept as the browser had it) and Arrow Down (the cursor goes into the rows).
 */
class SShopField : public SCompoundWidget {
public:
  SLATE_BEGIN_ARGS(SShopField) : _Context(nullptr), _Padding(FMargin(8.f, 4.f)), _MinHeight(0.f), _Radius(0.f), _FontPx(12.f) {}
  SLATE_ARGUMENT(const FCyberlaneUiContext*, Context)
  SLATE_ARGUMENT(FText, HintText)
  SLATE_ARGUMENT(FMargin, Padding)
  SLATE_ARGUMENT(float, MinHeight)
  SLATE_ARGUMENT(float, Radius)
  SLATE_ARGUMENT(float, FontPx)
  /** Fill, border, and the border and ring while focused. */
  SLATE_ARGUMENT(FLinearColor, Fill)
  SLATE_ARGUMENT(FLinearColor, Border)
  SLATE_ARGUMENT(FLinearColor, FocusedBorder)
  SLATE_ARGUMENT(FLinearColor, FocusedRing)
  SLATE_EVENT(FOnShopFieldChanged, OnTextChanged)
  SLATE_EVENT(FSimpleDelegate, OnEscape)
  SLATE_EVENT(FSimpleDelegate, OnArrowDown)
  SLATE_END_ARGS()

  void Construct(const FArguments& InArgs);
  /** The text from the view; ignored while it is what the field shows (the caret stays). Never tells OnTextChanged. */
  void Show(cl::view::Text Value);
  void SetHint(cl::view::Text Value);
  void TakeFocus(bool bSelectAll);
  bool HasFocus() const;
  bool IsEmpty() const;

private:
  virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect, FSlateWindowElementList& OutDrawElements,
                        int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;
  virtual FReply OnPreviewKeyDown(const FGeometry& Geometry, const FKeyEvent& Event) override;
  virtual FReply OnKeyDown(const FGeometry& Geometry, const FKeyEvent& Event) override;
  virtual FReply OnKeyUp(const FGeometry& Geometry, const FKeyEvent& Event) override;
  virtual FReply OnMouseButtonDown(const FGeometry& Geometry, const FPointerEvent& Event) override;
  void HandleChanged(const FText& NewText);

  const FCyberlaneUiContext* Context = nullptr;
  float Radius = 0.f;
  FLinearColor Fill, Border, FocusedBorder, FocusedRing;
  FOnShopFieldChanged OnTextChanged;
  FSimpleDelegate OnEscape, OnArrowDown;
  TSharedPtr<SEditableText> Line;
  CyberlaneUiText::FKept KeptHint;
  /** True while Show writes the text, so that the change is not told as the player's. */
  bool bSetting = false;
};
