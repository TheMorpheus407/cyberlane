// The interface's vector icons: the 16 line icons, the status glyphs and the camp buff glyphs, each drawn in the
// sheet's 12-unit square. As a widget, and as a paint function for a widget that draws many of them itself.
// Design: docs/unreal/modules/ui/tokens.md, section SIcon, and "The rule of the shared controls".
// Browser reference: game/hud/icons.ts:1-34, game/statusMarks.ts:40-227, 369-386.
#pragma once

#include "CoreMinimal.h"
#include "CyberlaneUiContext.h"
#include "Styling/SlateColor.h"
#include "Widgets/DeclarativeSyntaxSupport.h"
#include "Widgets/SLeafWidget.h"

namespace CyberlaneUiBrushes {
struct FPaint;
}

/** Which table an icon's name is looked up in. */
enum class ECyberlaneIconFamily : uint8 {
  /** The 16 line icons: "damage", "speed", "range", "move", "plating", "firewall", "shop", "menu", "map", "node",
      "gate", "core", "lock", "flag", "script", "close". An unknown name draws nothing. */
  Line,
  /** The status glyphs by the kind's name in lower case ("slow", "spell_shield"); an unknown kind shows its initial. */
  Status,
  /** The camp buffs by name ("ESCORT", "BITE", "OVERCLOCK"); an unknown name shows its initial. */
  Buff
};

namespace CyberlaneIcon {
/** An icon resolved once: keep it instead of the name and paint it every frame without a lookup. */
struct FGlyph {
  /** The row of the family's table, or INDEX_NONE. */
  int32 Index = INDEX_NONE;
  ECyberlaneIconFamily Family = ECyberlaneIconFamily::Line;
  /** The upper-case initial shown for an unknown status or buff; 0 for none. */
  TCHAR Initial = 0;
  bool operator==(const FGlyph& Other) const { return Index == Other.Index && Family == Other.Family && Initial == Other.Initial; }
};
/** Looks a name up in its family's table. Allocates nothing. */
FGlyph Find(ECyberlaneIconFamily Family, FStringView Name);
FGlyph Find(ECyberlaneIconFamily Family, cl::view::Text Name);
/** The view's status kind as the name of its glyph ("slow" for StatusKind::Slow), as an index for `Find`'s result. */
FGlyph FindStatus(cl::view::StatusKind Kind);
/**
 * Paints the glyph into the box of Paint.Geometry (the 12-unit view box mapped to the box's smaller side, centred):
 * strokes scale with it. `Spin` in turns rotates the glyph about its centre (the stun's: one turn per 1.1 s, the
 * caller's clock). Returns the highest layer used. Nothing is allocated per call beyond the element's vertices; the
 * tables' paths are flattened once at the first use.
 */
int32 Paint(const CyberlaneUiBrushes::FPaint& Paint, const FGlyph& Glyph, const FLinearColor& Colour, float Spin = 0.f);
/** Whether the glyph turns (the stun's), so that a holder knows it has to repaint while it shows. */
bool Spins(const FGlyph& Glyph);
}  // namespace CyberlaneIcon

/** One icon. It shows what it is told; a screen sets name, size and colour in its update. */
class SCyberlaneIcon : public SLeafWidget {
public:
  SLATE_BEGIN_ARGS(SCyberlaneIcon) : _Context(nullptr), _Family(ECyberlaneIconFamily::Line), _Size(12.f), _Colour(FSlateColor::UseForeground()) {}
  /** The interface's context (style, scale); it outlives the widget. */
  SLATE_ARGUMENT(const FCyberlaneUiContext*, Context)
  /** The icon's name in its family's table. */
  SLATE_ARGUMENT(FString, Icon)
  SLATE_ARGUMENT(ECyberlaneIconFamily, Family)
  /** The square's side in Slate units. */
  SLATE_ARGUMENT(float, Size)
  /** The colour; by default the text colour around the icon. */
  SLATE_ARGUMENT(FSlateColor, Colour)
  SLATE_END_ARGS()

  void Construct(const FArguments& InArgs);

  void SetIcon(FStringView InIcon, ECyberlaneIconFamily InFamily = ECyberlaneIconFamily::Line);
  void SetIcon(cl::view::Text InIcon, ECyberlaneIconFamily InFamily);
  void SetGlyph(const CyberlaneIcon::FGlyph& InGlyph);
  void SetSize(float InSize);
  void SetColour(const FSlateColor& InColour);

private:
  virtual FVector2D ComputeDesiredSize(float LayoutScaleMultiplier) const override;
  virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect, FSlateWindowElementList& OutDrawElements,
                        int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;
  /** Runs while a turning glyph shows, and only then. */
  EActiveTimerReturnType Turn(double Time, float DeltaSeconds);

  const FCyberlaneUiContext* Context = nullptr;
  CyberlaneIcon::FGlyph Glyph;
  float Size = 12.f;
  FSlateColor Colour = FSlateColor::UseForeground();
  double SpinStart = 0.0;
  TSharedPtr<FActiveTimerHandle> TurnTimer;
};
