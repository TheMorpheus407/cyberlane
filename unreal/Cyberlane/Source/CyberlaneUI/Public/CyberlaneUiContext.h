// Shared screen context, game hooks and open panels.
// Design: docs/unreal/modules/UI.md, section 3 (Files). Browser files: none.
#pragma once

#include "CoreMinimal.h"
#include "CyberlaneUiStyle.h"
#include "CyberlaneUiScale.h"
#include "client/view/frame.h"
#include "client/view/intents.h"

/** What CyberlaneGame gives the interface once per world. */
struct FCyberlaneUiHooks {
  /** UCyberlaneMatchSubsystem::Send receives the widget's intent. */
  TFunction<void(const cl::view::Intent&)> Send;

  /** ACyberlaneCameraRig::ToScreen projects map x, height and map y in metres to Slate units. False outside the view. */
  TFunction<bool(double MapX, double Height, double MapY, FVector2D& OutScreen)> ScreenOf;

  /** ACyberlaneCameraRig::Distance in metres. */
  TFunction<double()> CameraDistance;

  /** ACyberlaneCameraRig::Footprint gives the minimap the four ground points of the view in map metres. */
  TFunction<TArray<FVector2D>()> CameraFootprint;

  /** The minimap's left button sends the camera to this map point in metres. */
  TFunction<void(double MapX, double MapY)> LookAt;

  /** Whether the match confines the pointer and draws its own cursor. */
  TFunction<bool()> MouseHeld;
};

/** Panels whose open state the widgets read and write. */
struct FCyberlaneUiOpen {
  /** Whether the in-match menu is open. */
  bool bMenu = false;

  /** Whether the controls list is open. */
  bool bHelp = false;

  /** Whether the script chip's panel is open. */
  bool bScriptPanel = false;
};

/** Shared by every screen and refreshed by the subsystem at the start of every ApplyFrame. */
struct CYBERLANEUI_API FCyberlaneUiContext {
  /** The current frame during ApplyFrame, null outside it. A widget reads it only in its update. */
  const cl::view::Frame* Frame = nullptr;

  /** The viewport in Slate units (pixels divided by the DPI scale). */
  FVector2D Viewport = FVector2D(1920.0, 1080.0);

  /** Points to the style table returned by FCyberlaneUiStyle::Get(). */
  const FCyberlaneUiStyle* Style = nullptr;

  /** Updated from Viewport and the camera's distance before the screens are updated. */
  FCyberlaneUiScale Scale;

  /** Hooks supplied by CyberlaneGame once per world. */
  FCyberlaneUiHooks Hooks;

  /** Open state of the in-match menu, controls list and script panel. */
  FCyberlaneUiOpen Open;

  /**
   * The menu entry whose panel is open in the drawer (its tile's id), none outside the menu. When the language changes
   * the screens are built anew, and the menu opens this one again: the player goes on where the language was chosen.
   */
  FName MenuEntry;

  /**
   * The HUD's shared layouts of this interface, made at their first use (Private/Hud/TransientLayout.h and
   * PlateLayout.h: FCyberlaneTransientLayout::Of(Context), FCyberlanePlateLayout::Of(Context)). Mutable, because a
   * widget's update gets the context as const and the layouts are its working state, not its input.
   */
  mutable TSharedPtr<class FCyberlaneTransientLayout> Transients;
  mutable TSharedPtr<class FCyberlanePlateLayout> Plates;

  /** Sends the intent through the hook if bound. */
  void Send(const cl::view::Intent& Intent) const;

  /** Projects map x, height and map y in metres to Slate units. False outside the view or without the hook. */
  bool ScreenOf(double MapX, double Height, double MapY, FVector2D& OutScreen) const;

  /** Returns the camera distance in metres, or 24 without the hook. */
  double CameraDistance() const;

  /** Returns the four ground points in map metres, or an empty array without the hook. */
  TArray<FVector2D> CameraFootprint() const;

  /** Moves the camera to the map point in metres through the hook if bound. */
  void LookAt(double MapX, double MapY) const;

  /** Returns whether the match holds the mouse, or true without the hook. */
  bool MouseHeld() const;

  /** Context for a still or test. Sets the frame, viewport in Slate units, style and scale
     *  at a camera distance of 24 metres, with no hooks. The frame must outlive the context. */
  static FCyberlaneUiContext ForPicture(const cl::view::Frame& Frame, FVector2D Viewport);
};
