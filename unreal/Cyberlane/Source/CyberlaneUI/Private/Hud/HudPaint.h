// What every element of the match interface paints with: boxes, hairlines, gradients, lines, shapes and text with
// the sheet's tracking, in Slate units of the element's own box. Design: docs/unreal/modules/ui/hud.md, conventions
// (HUD frame, HUD label, HUD text shadow) and docs/unreal/modules/ui/tokens.md, sections 2, 3 and 6. The panel
// materials themselves (frame, bezel, metal) are CyberlaneUiBrushes'; this file places them and adds what the HUD's
// elements share beyond them.
//
// Layers. Slate may reorder what is drawn in one layer, so whatever must cover something else is drawn one layer
// higher: a canvas draws at its Layer, and Lift() raises it for what comes next.
#pragma once

#include "CoreMinimal.h"
#include "Fonts/SlateFontInfo.h"
#include "Layout/Geometry.h"
#include "Layout/SlateRect.h"
#include "Rendering/DrawElements.h"
#include "Rendering/RenderingCommon.h"
#include "Common/SIcon.h"
#include "Common/SPortrait.h"
#include "Common/SProgramIcon.h"
#include "CyberlaneUiContext.h"

struct FSlateBrush;

namespace CyberlaneHudPaint {

/** Where an element paints during one OnPaint: lengths are Slate units, the origin is the element's top left. */
struct FSurface {
  FSlateWindowElementList& Out;
  /** The layer the next call draws at. */
  mutable int32 Layer;
  const FGeometry& Geometry;
  const FCyberlaneUiContext& Context;
  /** Multiplies every colour's alpha. */
  float Opacity = 1.f;

  const FCyberlaneUiStyle& Style() const { return *Context.Style; }
  const FCyberlaneUiScale& Scale() const { return Context.Scale; }
  /** What follows covers what was drawn so far. */
  void Lift() const { ++Layer; }
  /** Device pixels per Slate unit. */
  float PixelScale() const { return Geometry.Scale; }
  /** A hairline's thickness: Units as whole device pixels, at least one, back in Slate units. */
  float Hair(float Units = 1.f) const;
};

/** The four sides of a box's border, each in its own colour (CSS border-top, -right, -bottom, -left). */
struct FSides {
  FLinearColor Top, Right, Bottom, Left;
  FSides(const FLinearColor& All) : Top(All), Right(All), Bottom(All), Left(All) {}
  FSides(const FLinearColor& InTop, const FLinearColor& InRight, const FLinearColor& InBottom, const FLinearColor& InLeft)
      : Top(InTop), Right(InRight), Bottom(InBottom), Left(InLeft) {}
};

// ---- Boxes -------------------------------------------------------------------------------------------------------

/** The box in one colour, its edges on whole device pixels. */
void Fill(const FSurface& Canvas, const FSlateRect& Box, const FLinearColor& Colour);
/** A border inside the box: Width units on every side (hairlines by FSurface::Hair), top and bottom over the full width. */
void Border(const FSurface& Canvas, const FSlateRect& Box, const FSides& Colours, float Width = 1.f);
/** A dashed border inside the box (the concealment marks, a dropped pickup): dashes and gaps of Dash units. */
void DashedBorder(const FSurface& Canvas, const FSlateRect& Box, const FLinearColor& Colour, float Dash);
/** Two colours across the box, left to right or top to bottom. */
void Blend(const FSurface& Canvas, const FSlateRect& Box, const FLinearColor& From, const FLinearColor& To, bool bVertical = false);
/** A gradient of the style over the box (terminal metal, terminal cell). */
void Gradient(const FSurface& Canvas, const FSlateRect& Box, const FCyberlaneUiGradient& Ramp);
/** The HUD frame over the box, with the bezel when BezelWidth > 0; lifts the canvas above it. */
void Frame(const FSurface& Canvas, const FSlateRect& Box, float BezelWidth = 0.f);
/** A box with rounded corners: filled in Fill, with a 1 px line in Line inside its edge (pills, cues, captions). */
void Rounded(const FSurface& Canvas, const FSlateRect& Box, float Radius, const FLinearColor& Fill, const FLinearColor& Line);
/** A brush stretched over the box. */
void Image(const FSurface& Canvas, const FSlateRect& Box, const FSlateBrush& Brush, const FLinearColor& Tint = FLinearColor::White);

/** The shared pictures in a box of the canvas: an icon (Spin in turns), a figure's portrait, a Program's tile. */
void Icon(const FSurface& Canvas, const FSlateRect& Box, const CyberlaneIcon::FGlyph& Glyph, const FLinearColor& Colour, float Spin = 0.f);
void Portrait(const FSurface& Canvas, const FSlateRect& Box, const CyberlanePortrait::FArt& Art, bool bFace,
              ECyberlanePortraitLook Look = ECyberlanePortraitLook::Normal);
void Tile(const FSurface& Canvas, const FSlateRect& Box, const CyberlaneProgramIcon::FTile& Tile);
/** The Credits mark contained in the box. */
void CreditMark(const FSurface& Canvas, const FSlateRect& Box);

// ---- Shapes ------------------------------------------------------------------------------------------------------

/** A mesh of coloured triangles in the canvas's units, collected and drawn as one element. */
class FMesh {
public:
  explicit FMesh(const FSurface& InCanvas);
  /** Adds a corner; the index is what Triangle takes. */
  SlateIndex Corner(FVector2D At, const FLinearColor& Colour);
  void Triangle(SlateIndex A, SlateIndex B, SlateIndex C);
  /** An axis-aligned box in one colour, its edges on whole device pixels when bSnap. */
  void Quad(const FSlateRect& Box, const FLinearColor& Colour, bool bSnap = true);
  /** A box whose left and right (or top and bottom) edges have two colours. */
  void BlendQuad(const FSlateRect& Box, const FLinearColor& From, const FLinearColor& To, bool bVertical);
  /** A convex outline, clockwise, as a fan. */
  void Convex(TConstArrayView<FVector2D> Points, const FLinearColor& Colour);
  /** A disc; a ring when Inner > 0; a part of either from StartTurns over SweepTurns (turns clockwise from 12 o'clock). */
  void Disc(FVector2D Centre, float Radius, const FLinearColor& Colour, float Inner = 0.f, float StartTurns = 0.f, float SweepTurns = 1.f);
  /** A straight stroke of the given width with butt ends. */
  void Stroke(FVector2D From, FVector2D To, float Width, const FLinearColor& Colour);
  /** Hands the triangles to Slate at the canvas's layer and empties the mesh. */
  void Draw();

private:
  const FSurface& Canvas;
  TArray<FSlateVertex> Vertices;
  TArray<SlateIndex> Indices;
};

/** An antialiased line through the points (a closed outline repeats its first point). */
void Line(const FSurface& Canvas, TConstArrayView<FVector2D> Points, const FLinearColor& Colour, float Width = 1.f);
/** A circle's outline, antialiased; dashed with Dash > 0 (dash and gap of that length). */
void Circle(const FSurface& Canvas, FVector2D Centre, float Radius, const FLinearColor& Colour, float Width = 1.f, float Dash = 0.f);

// ---- Text --------------------------------------------------------------------------------------------------------

enum class EAlign : uint8 { Start, Centre, End };

/** How a line of text is drawn. */
struct FInk {
  FSlateFontInfo Font;
  FLinearColor Colour = FLinearColor::White;
  /** A dark edge around the glyphs in device-independent units (0 = none): the HUD text shadow, a number's outline. */
  float Edge = 0.f;
  FLinearColor EdgeColour = FLinearColor::Black;
  /** A second copy under the text, moved by this much (0, 0 = none): a drop shadow. */
  FVector2D Drop = FVector2D::ZeroVector;
  FLinearColor DropColour = FLinearColor::Black;

  FInk() = default;
  FInk(const FSlateFontInfo& InFont, const FLinearColor& InColour) : Font(InFont), Colour(InColour) {}
  /** The same ink with the style's HUD text shadow (meter values, slot overlays). */
  FInk Shadowed(const FCyberlaneUiStyle& Style) const;
};

/**
 * The size of one line in Slate units: its width with the font's tracking (the engine's plain measure ignores it),
 * its height the font's line. PixelScale is the canvas's; an element that sizes itself before it is painted passes
 * the scale it was last painted at.
 */
FVector2D Measure(const FSlateFontInfo& Font, FStringView Text, float PixelScale = 1.f);
/** The text cut to MaxWidth with an ellipsis; unchanged when it fits. */
FString Elide(const FSlateFontInfo& Font, const FString& Text, float MaxWidth, float PixelScale = 1.f);
/**
 * One line of text placed by an anchor point: Horizontal says which of the line's ends (or its middle) lies on
 * Anchor.X, Vertical which of its top, middle or bottom lies on Anchor.Y. Returns the line's box.
 */
FSlateRect Text(const FSurface& Canvas, FVector2D Anchor, FStringView Text, const FInk& Ink, EAlign Horizontal = EAlign::Start,
                EAlign Vertical = EAlign::Start);
/** The text inside the box: aligned across it, centred in its height; cut with an ellipsis when bElide and it does not fit. */
FSlateRect TextIn(const FSurface& Canvas, const FSlateRect& Box, const FString& Text, const FInk& Ink, EAlign Horizontal = EAlign::Start,
                  bool bElide = true);

// ---- Colours -----------------------------------------------------------------------------------------------------

/** The absolute team colour a relation stands for, seen from the own team (hud.md, conventions). */
FLinearColor RelationColour(const FCyberlaneUiContext& Context, cl::view::Relation Relation, cl::view::Team OwnTeam, const FLinearColor& NoTeam);
/** The team a relation stands for, seen from the own team; Neutral for no team. */
cl::view::Team RelationTeam(cl::view::Relation Side, cl::view::Team OwnTeam);

}  // namespace CyberlaneHudPaint
