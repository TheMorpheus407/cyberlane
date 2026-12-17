/**
 * Panel and control brushes from docs/unreal/modules/ui/tokens.md, section UiBrushes.
 * Browser references are packages/client/src/ui/tokens.css (lines 63-127)
 * and packages/client/src/ui/components.css.
 */
#pragma once

#include "CoreMinimal.h"
#include "Rendering/DrawElements.h"
#include "Layout/Geometry.h"
#include "CyberlaneUiStyle.h"

/** Each brush uses the local geometry box and returns the highest Slate layer it used. */
namespace CyberlaneUiBrushes {

/** Where a function paints: the element list, the layer, the widget's geometry (its box is 0,0 to the local size),
    and the widget's opacity, which multiplies every colour's alpha. */
struct FPaint {
  /** Element list receiving the draw elements. */
  FSlateWindowElementList& Out;
  /** Starting Slate layer index. */
  int32 Layer;
  /** Widget geometry in local Slate units. */
  const FGeometry& Geometry;
  /** Unitless multiplier for every colour’s alpha. */
  float Opacity = 1.f;
};

/** Loads the pictures the brushes draw with (bezel, Credits mark); the screen host calls it at its start so that no
    paint loads anything. */
void Load();
/** A Paint for a part of the box: the rectangle at Offset with Size, in the local Slate units of Paint.Geometry. */
FPaint Inset(const FPaint& Paint, const FVector2D& Offset, const FVector2D& Size, FGeometry& OutGeometry);
/** The one white brush every tinted box of the interface is drawn with. */
const FSlateBrush& White();
/** The whole box in one colour. */
int32 Fill(const FPaint& Paint, const FLinearColor& Colour);
/** A rectangle of the box in one colour: Offset and Size in local Slate units. Its edges are snapped to device
    pixels, and a side thinner than one device pixel is drawn one device pixel wide: a 1 px line never drops out. */
int32 FillRect(const FPaint& Paint, const FVector2D& Offset, const FVector2D& Size, const FLinearColor& Colour);
/** Which sides of a box a border has. */
enum class ESides : uint8 { None = 0, Top = 1, Right = 2, Bottom = 4, Left = 8, All = 15 };
ENUM_CLASS_FLAGS(ESides)
/** A border inside the box's edge (CSS `border`), Thickness Slate units wide, on the named sides. */
int32 Outline(const FPaint& Paint, float Thickness, const FLinearColor& Colour, ESides Sides = ESides::All);
/** The keyboard focus outline (CSS `outline` with `outline-offset`): Width wide, Gap outside the box, in Colour
    (the style's accent). Drawn outside the box, so the widget must not be clipped to its own bounds. */
int32 FocusOutline(const FPaint& Paint, float Width, float Gap, const FLinearColor& Colour);
/** A line of text drawn at Offset (its top-left corner) in local Slate units, for a widget that paints its own text. */
int32 Text(const FPaint& Paint, const FVector2D& Offset, const FText& Text, const FSlateFontInfo& Font, const FLinearColor& Colour);
/** The size of a line of text in Slate units. Measures through the font cache: call when the text changes, not per paint. */
FVector2D TextSize(const FText& Text, const FSlateFontInfo& Font);

/** A filled polygon, points in local Slate units, clockwise, convex or not (triangulated as a fan from its centroid). */
int32 Polygon(const FPaint& Paint, TConstArrayView<FVector2D> Points, const FLinearColor& Fill);
/** `--cut-line`: the 1.3 px band along the cut of the top-right corner, Cut px wide and high, in Colour. */
int32 CutLine(const FPaint& Paint, float Cut, const FLinearColor& Colour);
/** The cut panel: `--cut-panel` (or `--cut-both` with bBothCuts) filled with Fill, a 1 px border in Border along
    the straight sides, and CutLine(Cut = 10, Border). Used by SPanel's Panel and Frame. */
int32 CutPanel(const FPaint& Paint, const FLinearColor& Fill, const FLinearColor& Border, bool bBothCuts = false);
/** `--shell-shape` with ShellCut in local Slate units, filled with `--terminal-metal`. */
int32 OctagonShell(const FPaint& Paint, float ShellCut);
/** A gradient of the style over the box (terminal metal, terminal cell, gold well), as vertex colours. */
int32 Gradient(const FPaint& Paint, const FCyberlaneUiGradient& Gradient);
/** The three inset lines of `--terminal-edge`: top 1 px, left 1 px, right 1 px and bottom 2 px. */
int32 TerminalEdge(const FPaint& Paint);
/** A shadow or glow of the style behind the box (painted outside it, the box itself left empty). */
int32 Shadow(const FPaint& Paint, const FCyberlaneUiShadow& Shadow);
/** The bezel: the nine-slice of `art/ui/gen/bezel.webp`, margin 45 source pixels, edges stretched, centre not
    drawn, at the drawn width Width (10 Unit, 16 px or the scale's BezelWidth). */
int32 Bezel(const FPaint& Paint, float Width);
/** The HUD frame of section 2: Shadow(HudShadow), Gradient(TerminalMetal), a 1 px border `--terminal-seam` whose
    top side is `--alloy-edge`, TerminalEdge; with BezelWidth > 0 the Bezel in place of the plain border. */
int32 HudFrame(const FPaint& Paint, float BezelWidth = 0.f);
/** The key cap's box (section SKeyCap): fill `--c-void`, border 1 px `--c-line-strong`. */
int32 KeyCap(const FPaint& Paint);
/** The primary button's fill: the box in Fill with its top-right corner cut by a 45° line whose legs are 8.5 px
    (6 px along the diagonal), with a 0.5 px soft edge. */
int32 PrimaryFill(const FPaint& Paint, const FLinearColor& Fill);
/** `art/ui/gen/credit.webp` contained in the box (centred, aspect kept). */
int32 CreditMark(const FPaint& Paint);
}  // namespace CyberlaneUiBrushes
