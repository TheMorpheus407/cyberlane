// The one base of every shared control a pointer or a key acts on (button, tab, check, slider, select, key button,
// a fold's summary): hover, press, activation, keyboard focus and its ring, and the 90 ms move between two states'
// colours, written once. Design: docs/unreal/modules/ui/tokens.md, "The rule of the shared controls".
// Browser reference: ui/components.css:40-51 (the states of `button` and the `:focus-visible` outline).
#pragma once

#include "CoreMinimal.h"
#include "CyberlaneUiContext.h"
#include "Widgets/SCompoundWidget.h"

namespace CyberlaneUiBrushes {
struct FPaint;
}

/** What a control is in at one moment. Pressed: the press began on it. The ring shows for keyboard focus only. */
struct FCyberlaneControlState {
  bool bEnabled = true;
  bool bHovered = false;
  bool bPressed = false;
  /** It has the keyboard focus, however it came (`:focus`). */
  bool bFocused = false;
  /** It has the keyboard focus and the focus came by keyboard (`:focus-visible`). */
  bool bFocusRing = false;
};

/** The three colours a state gives a control: its fill, its line (border or underline) and its text. */
struct FCyberlaneControlTone {
  FLinearColor Fill = FLinearColor::Transparent;
  FLinearColor Line = FLinearColor::Transparent;
  FLinearColor Ink = FLinearColor::White;
};

/** The focus outline of a control: the browser's `outline` width and `outline-offset`, in Slate units. */
struct FCyberlaneFocusRing {
  float Width = 2.f;
  float Gap = 1.f;
};

/**
 * A control. What every one of them does alike:
 * - Disabled is Slate's own (`.IsEnabled(false)`, `SetEnabled`): a disabled control takes no pointer and no key and
 *   paints `ToneOf` of the disabled state at once.
 * - Hover is `IsHovered()`. A press begins with the left button on the control and captures the pointer; releasing
 *   over the control activates it, releasing elsewhere does not. Enter and Space activate a focused control.
 * - A focusable control takes the keyboard focus on a press, as the browser's did, and shows no ring for it. The
 *   ring shows when the focus came by keyboard (`EFocusCause::Navigation`, `SetDirectly`) and is kept across a
 *   window change. A control made with IsFocusable(false) never holds the focus: after a click the game's keys go on
 *   to the game (a switch of the HUD, `hud.md`: "gives up the focus at once").
 * - Between two enabled states the tone moves over the style's `Fast` with its ease; nothing ticks while it rests.
 * A control never reads the frame: the screen that holds it calls its setters in the screen's update. Every setter
 * of a control compares and returns when nothing changed, so it may be called every frame.
 */
class SCyberlaneControl : public SCompoundWidget {
public:
  /** Whether the control takes the keyboard focus (by a press or by navigation). */
  void SetIsFocusable(bool bInIsFocusable);
  bool IsFocusable() const { return bFocusable; }
  bool IsPressed() const { return bPressed; }
  /** Gives the control the keyboard focus with its ring (a screen that opens puts the focus on its first control). */
  void TakeFocus();
  /** For pictures and tests: the control paints this state whatever pointer and focus say; unset to follow them again. */
  void ShowStateForPicture(const TOptional<FCyberlaneControlState>& InState);

  virtual bool SupportsKeyboardFocus() const override { return bFocusable; }

protected:
  /** Called by a control's Construct once it has stored the arguments ToneOf reads, before it makes its content.
      The context is the subsystem's (or a picture's) and outlives the widget. */
  void ConstructControl(const FCyberlaneUiContext* InContext, bool bInIsFocusable);

  const FCyberlaneUiContext& Ui() const { return *Context; }
  const FCyberlaneUiStyle& Style() const { return *Context->Style; }

  /** The colours of a state by the control's sheet. Pure: asked when a state changes, and for the disabled state while painting. */
  virtual FCyberlaneControlTone ToneOf(const FCyberlaneControlState& State) const = 0;
  /** The control was clicked (released over it) or activated by Enter or Space. */
  virtual void OnActivated() {}
  /** The left button went down on the control at this local point, or the pointer moved while it is held (a slider drags). */
  virtual void OnPressMoved(const FVector2D& /*Local*/, const FVector2D& /*LocalSize*/) {}
  /** A key the control understands itself (a slider's arrows), asked before Enter and Space activate; true when it took the key. */
  virtual bool OnControlKey(const FKey& /*Key*/) { return false; }
  /** The face under the content; by default the box in Tone.Fill with a 1 px border in Tone.Line. Returns the highest layer used. */
  virtual int32 PaintFace(const CyberlaneUiBrushes::FPaint& Paint, const FCyberlaneControlTone& Tone, const FCyberlaneControlState& State) const;
  /** The outline drawn for keyboard focus, in the style's accent. */
  virtual FCyberlaneFocusRing FocusRing() const { return {}; }
  /** Whether a press moves the control down 1 px (`button:active`). */
  virtual bool ShiftsWhenPressed() const { return true; }

  /** The state now (enabled as far as the control itself says; a disabled parent is known while painting). */
  FCyberlaneControlState State() const;
  /** After a setter changed what ToneOf answers (a tab became current): moves to the new tone. */
  void Restyle();
  /** For a control whose keyboard focus is a widget inside it (the field's editable text): shows or hides the ring. */
  void SetShowsFocusRing(bool bInShows);
  /** Whether a focus cause is the keyboard's (`:focus-visible`): Navigation or SetDirectly. */
  static bool IsKeyboardFocus(EFocusCause Cause);

  // SWidget
  virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect, FSlateWindowElementList& OutDrawElements,
                        int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;
  virtual void OnMouseEnter(const FGeometry& Geometry, const FPointerEvent& Event) override;
  virtual void OnMouseLeave(const FPointerEvent& Event) override;
  virtual FReply OnMouseButtonDown(const FGeometry& Geometry, const FPointerEvent& Event) override;
  virtual FReply OnMouseButtonDoubleClick(const FGeometry& Geometry, const FPointerEvent& Event) override;
  virtual FReply OnMouseButtonUp(const FGeometry& Geometry, const FPointerEvent& Event) override;
  virtual FReply OnMouseMove(const FGeometry& Geometry, const FPointerEvent& Event) override;
  virtual void OnMouseCaptureLost(const FCaptureLostEvent& Event) override;
  virtual FReply OnKeyDown(const FGeometry& Geometry, const FKeyEvent& Event) override;
  virtual FReply OnKeyUp(const FGeometry& Geometry, const FKeyEvent& Event) override;
  virtual FReply OnFocusReceived(const FGeometry& Geometry, const FFocusEvent& Event) override;
  virtual void OnFocusLost(const FFocusEvent& Event) override;
  virtual const FSlateBrush* GetFocusBrush() const override { return nullptr; }

private:
  void SetPressed(bool bInPressed);
  EActiveTimerReturnType StepTone(double Time, float DeltaSeconds);

  const FCyberlaneUiContext* Context = nullptr;
  bool bFocusable = true;
  bool bPressed = false;
  /** Enter or Space is down on the control: it activates on the key's release, as a button of the browser. */
  bool bKeyHeld = false;
  bool bFocused = false;
  bool bFocusRing = false;
  /** The ring as it was when the window took the focus away; restored when the window gives it back. */
  bool bRingBeforeWindowChange = false;
  TOptional<FCyberlaneControlState> PictureState;
  FCyberlaneControlTone From, To, Shown;
  float Blend = 1.f;
  TSharedPtr<FActiveTimerHandle> ToneTimer;
};
