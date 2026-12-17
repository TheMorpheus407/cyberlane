// What the HUD's dialogs and tool rows share: the tool button (the three of the tools panel, a dialog's close
// button, the script chip, the recap's reopen button), the dialog head, the pointer's state inside a painted element,
// and text broken into lines. Design: docs/unreal/modules/ui/hud.md, conventions ("Dialog head") and section
// ToolsPanel.cpp ("Tool button"). Browser reference: ui/hud-dialogs.css:1-12, ui/hud.css:183-189.
#pragma once

#include "CoreMinimal.h"
#include "HudElement.h"
#include "HudPaint.h"
#include "Input/Events.h"
#include "Input/Reply.h"

namespace CyberlaneHudDialog {

/**
 * Where the pointer is inside a painted element and what it holds down. The element feeds it from its mouse events;
 * a button is "clicked" when the left button is released over the box it went down on.
 */
struct FPointer {
  FVector2D At = FVector2D::ZeroVector;
  bool bInside = false;
  bool bDown = false;
  /** Where the left button went down. */
  FVector2D DownAt = FVector2D::ZeroVector;

  void Move(const FGeometry& Geometry, const FPointerEvent& Event);
  void Leave();
  void Press(const FGeometry& Geometry, const FPointerEvent& Event);
  /** Ends the press; true when it began and ended inside Box. Call for each button before Release. */
  bool Clicked(const FSlateRect& Box) const;
  void Release();
  bool Over(const FSlateRect& Box) const;
  bool Holds(const FSlateRect& Box) const;
};

/** What a tool button shows; parts that are empty are absent. */
struct FTool {
  /** An icon of 14 u before the text; Index INDEX_NONE for none. */
  CyberlaneIcon::FGlyph Icon;
  FString Text;
  /** A key cap after the text. */
  FString Key;
  /** The text's colour and face; the default is --c-ink in the text face at weight 600. */
  bool bMono = false;
  TOptional<FLinearColor> Ink;
  TOptional<FLinearColor> IconInk;
  /** Fill and border in the resting state (hover and press replace them unless bKeepTone). */
  TOptional<FLinearColor> Fill;
  TOptional<FLinearColor> Line;
  bool bKeepTone = false;
  /** A glow behind the button (the shop's gold). */
  const FCyberlaneUiShadow* Glow = nullptr;
  /** Least side in HUD units (29 for a tool, 26 for a close button, 23 and 24 for the script's) and horizontal padding. */
  float LeastUnits = 29.f;
  float PadUnits = 8.f;
};

/** The size a tool button takes for its content. */
FVector2D ToolSize(const FCyberlaneUiContext& Context, const FTool& Tool, float PixelScale);
/** Paints the tool button into the box in its state. Uses the surface's layer and the one above. */
void DrawTool(const CyberlaneHudPaint::FSurface& Surface, const FSlateRect& Box, const FTool& Tool, const FPointer& Pointer);
/** The close button of a dialog head: the `close` icon in a square of 26 u. */
const FTool& CloseTool();

/** The height of a dialog head. */
float HeadHeight(const FCyberlaneUiContext& Context);
/**
 * Paints a dialog head over the box's full width at its top: the cell ground, the bottom line, the title (as a HUD
 * label when bLabel, else the dialog title's face), and at the right end the close button, or the key cap when Key
 * is not empty. Returns the close button's box (empty with a key cap).
 */
FSlateRect DrawHead(const CyberlaneHudPaint::FSurface& Surface, const FSlateRect& Dialog, const FString& Title, bool bLabel, const FPointer& Pointer,
                    const FString& Key = FString());
/** The close button's box of a head drawn over Dialog (for hit tests outside painting). */
FSlateRect CloseBox(const FCyberlaneUiContext& Context, const FSlateRect& Dialog);

/** A key cap of the shared look (tokens.md, SKeyCap) with its left centre at the point; returns its box. */
FSlateRect DrawKeyCap(const CyberlaneHudPaint::FSurface& Surface, FVector2D LeftCentre, const FString& Key);
float KeyCapWidth(const FCyberlaneUiContext& Context, const FString& Key, float PixelScale);

/** The text broken into lines no wider than MaxWidth: at spaces, and inside a word that alone is too wide. Line breaks of the text are kept. */
void Wrap(const FSlateFontInfo& Font, const FString& Text, float MaxWidth, float PixelScale, TArray<FString>& OutLines);

/** While it lives, what the surface draws is cut to the box (a scrolling list, a clipped plate). */
class FClip {
public:
  FClip(const CyberlaneHudPaint::FSurface& InSurface, const FSlateRect& Box);
  ~FClip();
  FClip(const FClip&) = delete;
  FClip& operator=(const FClip&) = delete;

private:
  const CyberlaneHudPaint::FSurface& Surface;
};

/** A thin scrollbar thumb at the right edge of View for content of ContentHeight scrolled by Offset (tokens.md, SScroll). */
void DrawScrollThumb(const CyberlaneHudPaint::FSurface& Surface, const FSlateRect& View, float ContentHeight, float Offset);

/**
 * The interface's open states for an element that changes them on a click (the help's close button, the tools).
 * A screen's update gets the context as const; the context itself is the subsystem's own object and is not const.
 */
FCyberlaneUiOpen& OpenOf(const FCyberlaneUiContext& Context);

}  // namespace CyberlaneHudDialog

/**
 * A painted element that takes the pointer everywhere in its box (a dialog, a row of tool buttons): it keeps the
 * pointer's state for its buttons' hover and press, and nothing under it gets a press.
 */
class SCyberlaneHudDialog : public SCyberlaneHudElement {
public:
  void Construct(const FArguments& InArgs, const FCyberlaneUiContext& InContext);

protected:
  /** The left button was released; ask Pointer.Clicked(Box) for each button. */
  virtual void OnClick() {}
  /** The wheel turned by this many notches over the element (positive: away from the player). */
  virtual void OnWheel(float /*Notches*/) {}

  CyberlaneHudDialog::FPointer Pointer;

private:
  virtual FReply OnMouseMove(const FGeometry& Geometry, const FPointerEvent& Event) override;
  virtual void OnMouseLeave(const FPointerEvent& Event) override;
  virtual FReply OnMouseButtonDown(const FGeometry& Geometry, const FPointerEvent& Event) override;
  virtual FReply OnMouseButtonDoubleClick(const FGeometry& Geometry, const FPointerEvent& Event) override;
  virtual FReply OnMouseButtonUp(const FGeometry& Geometry, const FPointerEvent& Event) override;
  virtual FReply OnMouseWheel(const FGeometry& Geometry, const FPointerEvent& Event) override;
};
