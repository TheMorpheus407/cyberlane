// The shop's own colours and the paint functions every file of Private/Shop draws with.
// Design: docs/unreal/modules/ui/shop.md ("Colours and fonts used in this sheet" and the looks of its sections).
// Browser reference: packages/client/src/ui/shop.css, shop-controls.css, shop-drawers.css, shop/editor.css.
#pragma once

#include "CoreMinimal.h"
#include "Common/UiBrushes.h"
#include "CyberlaneUiStyle.h"
#include "Layout/SlateRect.h"

/**
 * Every colour the shop, the Program editor and the build orders use that the style table does not carry: the
 * `shop-*` tokens of the sheet and the values its sections give without a name, each named after what it colours.
 * One instance, read-only. A file of Private/Shop names a member; none holds a colour of its own.
 */
struct FShopPalette {
  static const FShopPalette& Get();

  // ---- The sheet's tokens.
  FLinearColor Rim, RimHi, RimSoft, PanelRim, Line, LineSoft, Inset, RowHover, DrawerBg;
  FCyberlaneUiGradient Frame, WindowBg, PanelBg, GoldFill, MinusFill;

  // ---- ShopWindow: overlay, shell, top bar, hero.
  FLinearColor BackdropCentre, BackdropEdge, VoidBackdrop;
  FCyberlaneUiShadow ShellGlow, ShellShadow, WindowInnerGlow;
  FLinearColor WindowInnerLine;
  FLinearColor SearchFocusRing;
  FCyberlaneUiShadow AccessDotOk, AccessDotWarn;
  FCyberlaneUiGradient HeroBg, HeroTopShade, HeroBottomShade, HeroArtFade;
  FLinearColor HeroInnerLine;
  FCyberlaneUiShadow HeroGlow, CaptionShadow, ChassisShadow, CreditsShadow, CreditsPulseBuy, CreditsPulseSell;
  FLinearColor ChassisFill, CreditsFill, CreditsTopLine, DeltaGainFill, DeltaSpendFill;

  // ---- SheetPanel: frame, head, containers by depth.
  FLinearColor PanelTopLine, ScrollTrack;
  FCyberlaneUiShadow PanelGlow;
  FCyberlaneUiGradient PanelHead;
  FLinearColor BlockFill, DrawerTopLine, EffectFill, EffectBorder, EffectHeadLine, TrayFill;

  // ---- The rows.
  FLinearColor SubRowLine, SubText, FocusFill, StatHint;
  FCyberlaneUiShadow IconGlow, ArtGlow;
  FLinearColor PillFill, PillCompactFill, PillCompactBorder, PillOpenFill;
  FCyberlaneUiShadow PillGlow, ChipGlow;
  FLinearColor ChipSelectedFill, PositiveBorder;

  // ---- RowControls: pips, the − and +, the pop, flash and badge.
  FLinearColor PipRing;
  FCyberlaneUiShadow PipBlueGlow, PipGoldGlow;
  FLinearColor MinusBorder, MinusHoverFill, MinusOffFill, MinusOffBorder, MinusOffGlyph;
  FCyberlaneUiShadow MinusGlow, PlusGlow, PlusHoverGlow;
  FLinearColor PlusTopLine, PlusHoverBorder, PlusHoverGlyph, PlusOffFill, PlusOffBorder;
  FLinearColor PopFill;
  FCyberlaneUiShadow PopShadow, PopGlow;
  FLinearColor FlashBuy, FlashSell, BadgeBuyFill, BadgeSellFill;

  // ---- Inspector.
  FLinearColor InspectorFill, Counterplay;
  FCyberlaneUiShadow InspectorShadow, InspectorGlow;

  // ---- The Program editor.
  FLinearColor ErrorBannerFill, ErrorBannerHead, ErrorBannerList, ErrorListFill, ErrorListInk, ErrorMarkFill;
  FLinearColor CardErrorRing, CardErrorFill, EdgeDelivery, EdgeEffect, EdgeAction, EdgeCondition, DearestFill;
};

/** Painting for the shop: boxes with round corners, soft glows, gradients inside an outline. Called from OnPaint;
    nothing here allocates per call beyond the element list's own entries. */
namespace ShopPaint {

using FPaint = CyberlaneUiBrushes::FPaint;

/** The whole box of a geometry in its local units. */
FSlateRect Whole(const FGeometry& Geometry);

/** A box with round corners (Radius in local units, the same at all four corners), filled, with a border of
    BorderWidth inside its edge. A transparent fill or border is not drawn. Edges are antialiased by the engine. */
void Box(const FPaint& Paint, const FSlateRect& Rect, const FLinearColor& Fill, const FLinearColor& Border = FLinearColor::Transparent,
         float BorderWidth = 1.f, float Radius = 0.f);
/** The same with a radius per corner: top left, top right, bottom right, bottom left. */
void Box(const FPaint& Paint, const FSlateRect& Rect, const FLinearColor& Fill, const FLinearColor& Border, float BorderWidth,
         const FVector4& Radii);

/** A glow or drop shadow around a round-cornered box: the CSS `box-shadow` of the style's record, drawn as rings
    whose opacity falls off over the blur. Nothing is drawn inside the box. */
void Glow(const FPaint& Paint, const FSlateRect& Rect, const FCyberlaneUiShadow& Shadow, float Radius = 0.f);

/** A gradient of the style inside a round-cornered box (CSS angle and stops over Rect). */
void Gradient(const FPaint& Paint, const FSlateRect& Rect, const FCyberlaneUiGradient& Ramp, float Radius = 0.f);
/** A gradient inside any outline (points clockwise, local units); the gradient line is that of Rect. */
void Gradient(const FPaint& Paint, const FSlateRect& Rect, const FCyberlaneUiGradient& Ramp, TConstArrayView<FVector2D> Outline);
/** A radial gradient over Rect: Centre at its middle to Edge at its corners (the overlay's backdrop). */
void Radial(const FPaint& Paint, const FSlateRect& Rect, const FLinearColor& Centre, const FLinearColor& Edge);

/** The octagon of `--shell-shape` for Rect with the given cut, clockwise from the top left. */
TArray<FVector2D, TInlineAllocator<8>> Octagon(const FSlateRect& Rect, float Cut);
/** A closed, antialiased line along an outline (the octagon's frame lines). */
void Outline(const FPaint& Paint, TConstArrayView<FVector2D> Points, const FLinearColor& Colour, float Thickness = 1.f);

/** A horizontal or vertical line of Thickness local units: its top-left corner at (X, Y), Length long. */
void HLine(const FPaint& Paint, float X, float Y, float Length, const FLinearColor& Colour, float Thickness = 1.f);
void VLine(const FPaint& Paint, float X, float Y, float Length, const FLinearColor& Colour, float Thickness = 1.f);
/** A dashed 1 px border inside Rect (the empty socket, the amount's scaling box): dashes and gaps of Dash units. */
void Dashed(const FPaint& Paint, const FSlateRect& Rect, const FLinearColor& Colour, float Dash = 3.f);

/** One line of text with its top-left corner at Position. */
void Text(const FPaint& Paint, FVector2D Position, const FString& Text, const FSlateFontInfo& Font, const FLinearColor& Colour);
/** The size of one line of text in local units. */
FVector2D Measure(const FString& Text, const FSlateFontInfo& Font);

/** The focus ring of the shop: a 2 px accent outline drawn Inset units inside Rect (negative: outside). */
void FocusRing(const FPaint& Paint, const FSlateRect& Rect, const FCyberlaneUiStyle& Style, float Inset = 2.f, float Radius = 0.f);

}  // namespace ShopPaint
