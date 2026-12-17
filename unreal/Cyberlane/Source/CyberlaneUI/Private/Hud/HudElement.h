// The frame every element of the match interface is built in. An element is one widget that paints itself: in its
// update it takes from the frame what it shows (a copy; the frame is gone after the call) and says where on the
// viewport it stands; when Slate paints it, it draws that copy with CyberlaneHudPaint. Nothing is made per frame:
// no child widgets, no brushes, and a text is copied only when it changed.
//
// Why painted and not composed of child widgets: the sheet gives every element's sizes in the HUD's units and the
// world marks number in the hundreds; one widget per element keeps the layout the sheet's arithmetic and the cost
// one paint call. Controls a player operates with keys (the in-match menu's rows) are still the shared controls.
//
// A file registers its element with CyberlaneHud::Entry<TElement>(Layer, Shown). Design: docs/unreal/modules/UI.md,
// sections 2 and 3 (screens, layers, FCyberlaneScreenEntry::Update), docs/unreal/modules/ui/hud.md (conventions).
#pragma once

#include "CoreMinimal.h"
#include "CyberlaneScreenRegistry.h"
#include "CyberlaneUiContext.h"
#include "HudPaint.h"
#include "Widgets/DeclarativeSyntaxSupport.h"
#include "Widgets/SCompoundWidget.h"
#include "Widgets/SLeafWidget.h"
#include <string>

/** One element of the match interface. */
class SCyberlaneHudElement : public SLeafWidget {
public:
  SLATE_BEGIN_ARGS(SCyberlaneHudElement) {}
  SLATE_END_ARGS()

  /** The element keeps the interface's context, which outlives every widget (the subsystem owns it). */
  void Construct(const FArguments& InArgs, const FCyberlaneUiContext& InContext);

  /**
   * Once per applied frame while the element's screen is shown, with Context.Frame set: copy what is shown, and set
   * Box. An element with nothing to show leaves Box empty and is not painted.
   */
  virtual void Take(const FCyberlaneUiContext& InContext) = 0;

  /** Where the element stands, in Slate units of the viewport. Its pointer events arrive inside this box only. */
  const FSlateRect& GetBox() const { return Box; }

protected:
  /** Paints the copy; the canvas's origin is Box's top left, and painting may reach outside Box (a shadow, a chip above a panel). */
  virtual void Draw(const CyberlaneHudPaint::FSurface& Canvas) const = 0;

  /** The scale of the last paint, for sizes an element needs in Take (a text's width); 1 before the first paint. */
  float PaintedScale() const { return LastScale; }
  /** The whole viewport as the element's box (world marks, the vignette). */
  void TakeViewport(const FCyberlaneUiContext& InContext) { Box = FSlateRect(0.f, 0.f, InContext.Viewport.X, InContext.Viewport.Y); }

  const FCyberlaneUiContext* Context = nullptr;
  FSlateRect Box = FSlateRect(0.f, 0.f, 0.f, 0.f);

private:
  virtual FVector2D ComputeDesiredSize(float LayoutScaleMultiplier) const override;
  virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect, FSlateWindowElementList& OutDrawElements,
                        int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;

  mutable float LastScale = 1.f;
};

/** What a registered element's Make returns: it fills the screen's slot and stands its element in the element's box. */
class SCyberlaneHudScreen : public SCompoundWidget {
public:
  SLATE_BEGIN_ARGS(SCyberlaneHudScreen) {}
  SLATE_END_ARGS()

  void Construct(const FArguments& InArgs, const TSharedRef<SCyberlaneHudElement>& InElement);
  /** The host's update: the element takes the frame, and the screen is laid out and painted anew. */
  void Update(const FCyberlaneUiContext& InContext);
  SCyberlaneHudElement& Element() const { return *HudElement; }

private:
  virtual void OnArrangeChildren(const FGeometry& AllottedGeometry, FArrangedChildren& ArrangedChildren) const override;
  virtual FVector2D ComputeDesiredSize(float LayoutScaleMultiplier) const override;

  TSharedPtr<SCyberlaneHudElement> HudElement;
};

/**
 * A text of the frame kept between frames: the frame's bytes are compared first, and the string is made anew only
 * when they differ (most texts of the HUD stay the same for many frames). The painted elements' form of
 * CyberlaneUiText::FKept: a string to shape instead of a text for a text block, in capitals where the sheet says so.
 */
class FCyberlaneHudText {
public:
  /** Takes the view's text; true when it changed. bUpper: shown in capitals (the sheet's "upper case"). */
  bool Set(cl::view::Text From, bool bUpper = false);
  const FString& operator*() const { return Shown; }
  bool IsEmpty() const { return Shown.IsEmpty(); }

private:
  std::string Bytes;
  FString Shown;
  bool bSet = false;
};

namespace CyberlaneHud {

/** The update every element's entry carries (the host hands back what Make returned). */
void UpdateScreen(SWidget& Screen, const FCyberlaneUiContext& Context);

/** The registry entry of an element class: made once per interface, shown by Shown, updated through Take. */
template <typename TElement>
FCyberlaneScreenEntry Entry(int32 Layer, bool (*Shown)(const cl::view::Frame&)) {
  return FCyberlaneScreenEntry{Layer,
                               [](FCyberlaneUiContext& Context) -> TSharedRef<SWidget> {
                                 const TSharedRef<TElement> Element = SNew(TElement, Context);
                                 return SNew(SCyberlaneHudScreen, StaticCastSharedRef<SCyberlaneHudElement>(Element));
                               },
                               Shown, &UpdateScreen};
}

/** Shown for every element of a match: while it runs, and from its loading on (behind the card, under the countdown). */
bool InMatch(const cl::view::Frame& Frame);

}  // namespace CyberlaneHud
