// HUD and world-mark scaling from docs/unreal/modules/UI.md section 3
// and ui/tokens.md sections 9 and UiScale. The browser defines the --hud-* rules
// in C/ui/hud.css:1-12 and the --ws rule in C/game/game.ts:2333-2338.
#pragma once

#include "CoreMinimal.h"

/** Scaling values the UI context holds and the host updates every frame. */
struct CYBERLANEUI_API FCyberlaneUiScale {
  /** Sets every member from the viewport in Slate units and the camera distance in metres. */
  void Update(FVector2D Viewport, double CameraDistance = 24.0);

  /** Returns max(Min, min(Share, Max)) in the units of the arguments. */
  static float Clamp(float Min, float Share, float Max);

  /** P percent of the viewport width, in Slate units. */
  float Vw(float P) const;

  /** P percent of the viewport height, in Slate units. */
  float Vh(float P) const;

  /** Viewport width and height in Slate units (pixels divided by the DPI scale). */
  FVector2D Viewport = FVector2D(1920.0, 1080.0);

  /** HUD unit in Slate units, clamp(1, 0.076 vw, 1.4). */
  float Unit = 1.4f;

  /** Distance of HUD panels from the viewport edge in Slate units, clamp(12, 1.05 vw, 20). */
  float Edge = 20.f;

  /** Inner padding of HUD panels in Slate units, 8 × Unit. */
  float Pad = 11.2f;

  /** HUD body text size in Slate units, 11 × Unit. */
  float Text = 15.4f;

  /** HUD label size in Slate units, 9 × Unit. */
  float Micro = 12.6f;

  /** Least height of the top strip in Slate units, 68 × Unit. */
  float TopHeight = 95.2f;

  /** Side of a Program slot in Slate units, clamp(37, 3 vw, 54). */
  float Slot = 54.f;

  /** Octagon cut in Slate units, clamp(10, 0.86 vw, 18). */
  float ShellCut = 16.512f;

  /** Default bezel width in Slate units, clamp(19, 1.85 vw, 36). */
  float BezelWidth = 35.52f;

  /** Exact, unitless scale for marks anchored in the world, from the --ws rule in section 9. */
  float WorldScale = 1.2f;
};
