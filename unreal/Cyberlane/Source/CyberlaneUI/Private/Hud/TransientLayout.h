// The stacks and bands the HUD's transient elements sit in, which of them show together, and the screen boxes other
// layouts must keep clear. Design: docs/unreal/modules/ui/hud.md, "TransientLayout.cpp". Browser reference:
// game/hud/transientLayoutModel.ts, transientLayoutView.ts, noticeClearance.ts, ui/hud-transients.css.
//
// How the transient widgets use it (the sheet's "mount into it", in Slate's terms). Every transient element is a
// screen of its own that fills its layer; in its update it tells the layout whether it has something to show and how
// large that is, and gets back whether it shows this frame and the box it stands in:
//
//   const FCyberlaneTransientBox Place = FCyberlaneTransientLayout::Of(Context).Report(Context, ECyberlaneTransient::Toast, bHasMessage, DesiredSize);
//
// The layout answers from what all items reported in the round before (a round is one update of every shown
// screen: it ends when the frame's clock moves or an item reports a second time; an item that appears waits one round
// for its place), so the order in which the screens update does not matter. A still that updates its screens once
// shows no transient element: it updates them twice. The five fixed panels report their boxes the same
// way (ReportFixed). All boxes are Slate units of the viewport, y growing downward.
#pragma once

#include "CoreMinimal.h"
#include "Layout/SlateRect.h"

struct FCyberlaneUiContext;

/** The items of the sheet's table "Stacks, bands and items", in its order (stack, band, precedence). */
enum class ECyberlaneTransient : uint8 {
  Threats,       // upper, safety
  Banner,        // upper, objective
  Relay,         // upper, objective
  UpperCues,     // upper, warning
  FirstCast,     // lower, instruction
  Move,          // lower, instruction
  FirstProgram,  // lower, instruction
  FollowLane,    // lower, instruction
  Toast,         // lower, feedback
  LowerCues,     // lower, feedback
  Captions,      // lower, speech; on the result screen the result stack
  ProgramTip,    // lower, details
  KillFeed,      // feed, takedowns
  LeftCues,      // left, warning
  RightCues,     // right, warning
  Count
};

/** The fixed panels whose boxes the layouts keep clear ("FixedBounds"; the upper stack is the layout's own). */
enum class ECyberlaneFixedPanel : uint8 { TopStrip, Tools, OwnPanel, MinimapDock, ActionBar, Count };

/** What decides which items may show (the algorithm's step 1). */
enum class ECyberlaneTransientSurface : uint8 { Match, Modal, Result };

/** Where an item stands this frame. */
struct FCyberlaneTransientBox {
  /** False: the item is hidden this frame (it keeps running its own time). */
  bool bShown = false;
  /** Its box in the viewport; the item draws itself inside it. Empty while hidden. */
  FSlateRect Box = FSlateRect(0.f, 0.f, 0.f, 0.f);
};

/** The transient layout of one interface (one per FCyberlaneUiContext). */
class FCyberlaneTransientLayout {
public:
  /** The layout of the context's interface, made at the first call. */
  static FCyberlaneTransientLayout& Of(const FCyberlaneUiContext& Context);

  /**
   * An item's word for this frame, said in its screen's update: whether it has something to show, and the size its
   * content wants at the width MaxWidth(Context, Item) allows. Returns whether it shows and where, by the algorithm
   * over what every item reported in the round before. CentreX: where the item's middle stands on the viewport when
   * that is not its stack's middle (the first-cast guide stands over its slot); negative for the stack's.
   */
  FCyberlaneTransientBox Report(const FCyberlaneUiContext& Context, ECyberlaneTransient Item, bool bHasContent, FVector2D DesiredSize,
                                float CentreX = -1.f);

  /** The widest an item may be: its stack's width ("Anchors and sizes"). */
  float MaxWidth(const FCyberlaneUiContext& Context, ECyberlaneTransient Item) const;

  /** A fixed panel's box of this frame, said in its screen's update; an empty box while it is not up. */
  void ReportFixed(ECyberlaneFixedPanel Panel, const FSlateRect& Box);

  /** The surface of the frame the items last reported in. */
  ECyberlaneTransientSurface Surface() const;

  /** The boxes of the fixed panels and of the upper stack, each only while it has a width and a height. */
  TArray<FSlateRect> FixedBounds() const;

  /** The header's box (strip and upper stack together); false while the strip has no box. */
  bool HeaderBounds(FSlateRect& Out) const;

  /** For a label whose bottom centre is (X, Y): the Y that keeps it clear of the header ("ClearHeader"). */
  float ClearHeader(float X, float Y, float HalfWidth, float Height) const;

  /** The boxes of every shown item, except FollowLane. */
  TArray<FSlateRect> OccupiedBounds() const;

  /** True when every one of Boxes lies fully to the left, right, above or below Box (edges that touch are clear). */
  static bool ClearOf(const FSlateRect& Box, TConstArrayView<FSlateRect> Boxes);

  /**
   * The algorithm alone, for the tests: which items show on a surface, given which have something to show
   * (both arrays indexed by ECyberlaneTransient, of length Count).
   */
  static void Choose(ECyberlaneTransientSurface Surface, TConstArrayView<bool> HasContent, TArrayView<bool> OutShown);

private:
  struct FItem {
    bool bHasContent = false;
    /** Said its word since the stacks were last arranged: a second word from the same item starts a new round. */
    bool bReported = false;
    float CentreX = -1.f;
    FVector2D DesiredSize = FVector2D::ZeroVector;
    FCyberlaneTransientBox Place;
  };
  /** Arranges the stacks from the items' last reports; run when a new round's first report comes in. */
  void Arrange(const FCyberlaneUiContext& Context);

  FItem Items[static_cast<int32>(ECyberlaneTransient::Count)];
  FSlateRect Fixed[static_cast<int32>(ECyberlaneFixedPanel::Count)];
  FSlateRect UpperStack = FSlateRect(0.f, 0.f, 0.f, 0.f);
  ECyberlaneTransientSurface CurrentSurface = ECyberlaneTransientSurface::Match;
  /** The frame clock the stacks were last arranged for. */
  double ArrangedAt = -1.0;
};
