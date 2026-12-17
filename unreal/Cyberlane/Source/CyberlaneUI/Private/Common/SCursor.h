// The game's own cursor: the pointer, the attack mark and the attack-move sight, drawn at the pointer's place.
// Design: docs/unreal/modules/ui/tokens.md, section SCursor, and "The rule of the shared controls".
// Browser reference: ui/menu.css:157-191, game/virtualPointer.ts:92-111, game/game.ts:2827-2830.
// The tooltip beside the pointer is STooltip.h's.
#pragma once

#include "CoreMinimal.h"
#include "CyberlaneUiContext.h"
#include "Widgets/DeclarativeSyntaxSupport.h"
#include "Widgets/SLeafWidget.h"

/**
 * The cursor: a leaf that fills the viewport, takes no pointer event and paints one shape at the pointer. It shows
 * what it is told; the screen that holds it sets everything in its update, and every setter compares.
 */
class SCyberlaneCursor : public SLeafWidget {
public:
  SLATE_BEGIN_ARGS(SCyberlaneCursor) : _Context(nullptr) {}
  /** The interface's context (style, scale); it outlives the widget. */
  SLATE_ARGUMENT(const FCyberlaneUiContext*, Context)
  SLATE_END_ARGS()

  void Construct(const FArguments& InArgs);

  /** The hot spot in Slate units of the viewport (the widget's own box). */
  void SetPointer(FVector2D InPointer);
  /** The view's cursor of the frame (`Hud::cursor`): none, attack, attack-move; aim draws the ordinary pointer. */
  void SetMode(cl::view::Hud::Cursor InMode);
  /** Whether the match holds the mouse. Held: the pointer and the two marks of `.match-cursor`. Not held: only the
      attack-move sight of the browser's cursor image (the plain pointer and the attack crosshair are the system's). */
  void SetIsMouseHeld(bool bInHeld);
  /** Over the open field (no HUD element under the pointer, no minimap drag): the modes' marks show only there. */
  void SetIsOverOpenField(bool bInOverField);
  /** Over a control: the ordinary pointer takes the accent colour. */
  void SetIsOverControl(bool bInOverControl);

private:
  virtual FVector2D ComputeDesiredSize(float LayoutScaleMultiplier) const override;
  virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect, FSlateWindowElementList& OutDrawElements,
                        int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;

  const FCyberlaneUiContext* Context = nullptr;
  FVector2D Pointer = FVector2D::ZeroVector;
  cl::view::Hud::Cursor Mode = cl::view::Hud::Cursor::None;
  bool bMouseHeld = false;
  bool bOverOpenField = false;
  bool bOverControl = false;
};
