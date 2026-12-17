// A transient element that is one line of text in a HUD frame with one coloured side: the banner, the toast, the
// Relay's chip. Each of the three files says its item, text, look and colours; this is what they share: the size by
// content up to the stack's width, the report to the transient layout, the frame, the side and the cut text.
// Design: docs/unreal/modules/ui/hud.md, sections Banner.cpp, Toast.cpp, RelayChip.cpp (ui/hud.css:205-213,
// ui/hud-programs.css:75-78).
#pragma once

#include "CoreMinimal.h"
#include "HudElement.h"
#include "TransientLayout.h"

/** How such a line looks; lengths in plain pixels, as the style sheet has them. */
struct FCyberlaneTransientLineLook {
  float PadX = 0.f, PadY = 0.f;
  /** CSS weight of the text (at the HUD's text size, in the text face). */
  int32 Weight = 400;
  /** The side of the frame drawn in the line's side colour. */
  enum class ESide : uint8 { Bottom, Left } Side = ESide::Bottom;
  /** A line icon before the text (0 = none), its side and the gap after it. */
  const TCHAR* Icon = nullptr;
  float IconSide = 0.f, IconGap = 0.f;
};

/** The line itself, kept by its element. */
class FCyberlaneTransientLine {
public:
  explicit FCyberlaneTransientLine(const FCyberlaneTransientLineLook& InLook);

  /**
   * In the element's Take: the text of the frame (empty: nothing to show), measured at PixelScale and reported as
   * Item. Returns the element's box: the place the layout gave, empty while the line is hidden.
   */
  FSlateRect Take(const FCyberlaneUiContext& Context, ECyberlaneTransient Item, cl::view::Text Text, float PixelScale);
  /** In the element's Draw (the canvas's origin is the box's top left). */
  void Draw(const CyberlaneHudPaint::FSurface& Canvas, const FLinearColor& Ink, const FLinearColor& SideColour, const FLinearColor& IconColour) const;

private:
  FCyberlaneTransientLineLook Look;
  FCyberlaneHudText Line;
  CyberlaneIcon::FGlyph Glyph;
  FVector2D Size = FVector2D::ZeroVector;
  float TextWidth = 0.f;
  float MeasuredAt = 0.f;
};
