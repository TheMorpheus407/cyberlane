// A Program's tile, covering its box and tinted by damage type. As a widget, and as a paint function for a widget
// that draws many of them itself.
// Design: docs/unreal/modules/ui/tokens.md, section SProgramIcon, and "The rule of the shared controls".
// Browser reference: programs/iconUrls.ts, content/program-icons.json.
#pragma once

#include "CoreMinimal.h"
#include "CyberlaneUiContext.h"
#include "Widgets/DeclarativeSyntaxSupport.h"
#include "Widgets/SLeafWidget.h"

namespace CyberlaneUiBrushes {
struct FPaint;
}

namespace CyberlaneProgramIcon {
/** A tile with its tint resolved once: keep it instead of the two texts. */
struct FTile {
  /** The row of the loaded tiles; the fallback tile's for an unknown id; INDEX_NONE for an empty id (nothing painted). */
  int32 Index = INDEX_NONE;
  /** 0 none, 1 kinetic, 2 tech, 3 override. */
  uint8 Tint = 0;
  bool operator==(const FTile& Other) const { return Index == Other.Index && Tint == Other.Tint; }
};
/**
 * Looks up the view's icon id (`ProgramSlot::icon`, `ScoreRow::programs`: "<set>/<nn>", also with the shop's prefix
 * "tile:") and its tint (`ProgramSlot::tint`, `Shop`'s `iconTint`: "kinetic", "tech", "override" or empty).
 * The first call loads every tile and keeps them; no call after it loads.
 */
FTile Find(cl::view::Text Icon, cl::view::Text Tint);
/** Paints the tile covering the box of Paint.Geometry (cropped, not stretched). One draw element; nothing allocated per call. */
int32 Paint(const CyberlaneUiBrushes::FPaint& Paint, const FTile& Tile);
}  // namespace CyberlaneProgramIcon

/** One Program's tile. It fills the box it is given; a screen sets icon and tint in its update. */
class SCyberlaneProgramIcon : public SLeafWidget {
public:
  SLATE_BEGIN_ARGS(SCyberlaneProgramIcon) : _Context(nullptr), _Size(0.f) {}
  /** The interface's context (style, scale); it outlives the widget. */
  SLATE_ARGUMENT(const FCyberlaneUiContext*, Context)
  /** The tile's side in Slate units as the desired size; 0 for a tile that takes its size from its slot. */
  SLATE_ARGUMENT(float, Size)
  SLATE_END_ARGS()

  void Construct(const FArguments& InArgs);

  /** The view's two texts of the Program; compares after the lookup and returns when the tile is the same. */
  void SetIcon(cl::view::Text InIcon, cl::view::Text InTint);
  void SetTile(const CyberlaneProgramIcon::FTile& InTile);
  void SetSize(float InSize);

private:
  virtual FVector2D ComputeDesiredSize(float LayoutScaleMultiplier) const override;
  virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect, FSlateWindowElementList& OutDrawElements,
                        int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;

  const FCyberlaneUiContext* Context = nullptr;
  CyberlaneProgramIcon::FTile Tile;
  float Size = 0.f;
};
