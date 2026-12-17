// A figure's picture in a clipping box: the face cropped from its splash, or the bust. As a widget, and as a paint
// function for a widget that draws many of them itself.
// Design: docs/unreal/modules/ui/tokens.md, section SPortrait, and "The rule of the shared controls".
// Browser reference: menu/art.ts:12-33, game/hud/portrait.ts, ui/hud.css:29-35.
#pragma once

#include "CoreMinimal.h"
#include "CyberlaneUiContext.h"
#include "Widgets/DeclarativeSyntaxSupport.h"
#include "Widgets/SLeafWidget.h"

namespace CyberlaneUiBrushes {
struct FPaint;
}

/** The colour treatment of the picture. The border around it is the caller's. */
enum class ECyberlanePortraitLook : uint8 {
  Normal,
  /** Offline in the top strip: grey scale, brightness 0.36. */
  OfflineStrip,
  /** Offline in the own panel: grey scale, brightness 0.65. */
  OfflinePanel,
  /** Unknown: saturation 0.45, brightness 0.7. */
  Unknown
};

namespace CyberlanePortrait {
/** A figure's pictures resolved once: keep it instead of the id. */
struct FArt {
  /** The row of the loaded figures, or INDEX_NONE for a figure without pictures (nothing is painted). */
  int32 Index = INDEX_NONE;
  bool operator==(const FArt& Other) const { return Index == Other.Index; }
};
/** Looks a figure id up ("lux"). The first call loads the pictures of every figure and keeps them; no call after it loads. */
FArt Find(cl::view::Text Figure);
/**
 * Paints the figure into the box of Paint.Geometry, clipped to it: the face crop by the sheet's rule when bFace and
 * the figure has a face box, else the bust covering the box from the top centre. Returns the highest layer used.
 * One draw element; nothing allocated per call.
 */
int32 Paint(const CyberlaneUiBrushes::FPaint& Paint, const FArt& Art, bool bFace, ECyberlanePortraitLook Look = ECyberlanePortraitLook::Normal);
}  // namespace CyberlanePortrait

/** One portrait. It fills the box it is given; a screen sets figure and look in its update. */
class SCyberlanePortrait : public SLeafWidget {
public:
  SLATE_BEGIN_ARGS(SCyberlanePortrait) : _Context(nullptr), _IsFace(true), _Look(ECyberlanePortraitLook::Normal) {}
  /** The interface's context (style, scale); it outlives the widget. */
  SLATE_ARGUMENT(const FCyberlaneUiContext*, Context)
  /** The figure's id ("lux"); empty paints nothing. */
  SLATE_ARGUMENT(FString, Figure)
  /** The face crop (falls back to the bust for a figure without a face box); false for the bust. */
  SLATE_ARGUMENT(bool, IsFace)
  SLATE_ARGUMENT(ECyberlanePortraitLook, Look)
  SLATE_END_ARGS()

  void Construct(const FArguments& InArgs);

  void SetFigure(cl::view::Text InFigure);
  void SetIsFace(bool bInIsFace);
  void SetLook(ECyberlanePortraitLook InLook);

private:
  virtual FVector2D ComputeDesiredSize(float LayoutScaleMultiplier) const override;
  virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect, FSlateWindowElementList& OutDrawElements,
                        int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;

  const FCyberlaneUiContext* Context = nullptr;
  CyberlanePortrait::FArt Art;
  bool bFace = true;
  ECyberlanePortraitLook Look = ECyberlanePortraitLook::Normal;
};
