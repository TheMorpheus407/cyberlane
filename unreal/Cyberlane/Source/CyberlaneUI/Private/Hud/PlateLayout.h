// Keeps bars with their name tags ("plates") apart on the screen and out of the HUD's panels: priority own, focus,
// Operative, other; smoothed over time. Design: docs/unreal/modules/ui/hud.md, "PlateLayout.cpp". Browser reference:
// game/plateLayout.ts, game/game.ts:2761-2805, 3353-3368, 3685-3692, game/bars.ts:44-52, 191-198.
//
// Who calls what. WorldBars knows the bars (their places and sizes are its sheet's): in its update it hands every
// bar of the frame to Layout, which runs the sheet's steps 1 to 3, and then draws each bar at its plate's offset.
// NameTags and StatusRows read the same plates (PlateOf) and add the same offset; a unit without a plate has no tag
// and no row. CombatNumbers and ObjectiveLabels read Obstacles; CombatNumbers hands in its personal boxes for the
// next frame's obstacle list. A reader that updates before WorldBars in a frame sees the plates of the frame before.
// All lengths are Slate units of the viewport, y growing downward.
#pragma once

#include "CoreMinimal.h"
#include "Layout/SlateRect.h"

struct FCyberlaneUiContext;

/** A bar's rank among the plates: the sheet's priorities 0 to 3. */
enum class ECyberlanePlateRank : uint8 { Other = 0, Operative = 1, Focus = 2, Own = 3 };

/** One bar of the frame as WorldBars hands it in (step 1 works on these). */
struct FCyberlanePlateBar {
  /** The entity's or the structure's id; with bStructure the plate's key. */
  int32 Id = 0;
  bool bStructure = false;
  bool bOperative = false;
  /** The bar's centre in map metres (x, height, y) and its inner width W in metres. */
  FVector Centre = FVector::ZeroVector;
  float Width = 1.f;
  ECyberlanePlateRank Rank = ECyberlanePlateRank::Other;
  /** A camp buff or any status other than a shield: the plate is taller above ("a row of marks"). */
  bool bMarksRow = false;
  /** Takes part in the separation of step 2: Operatives, structures, the Wrecker and mechs, and the focus. */
  bool bSeparates = false;
  /** The own Operative only: the map point of its feet (x, 0, y), for its body's obstacle box. */
  FVector Feet = FVector::ZeroVector;
};

/** A plate: where its bar, tag and row are moved to, and the box they take. */
struct FCyberlanePlate {
  /** Added to the bar's screen point. */
  FVector2D Offset = FVector2D::ZeroVector;
  FSlateRect Box = FSlateRect(0.f, 0.f, 0.f, 0.f);
  ECyberlanePlateRank Rank = ECyberlanePlateRank::Other;
  /** The bar's screen point before the offset, and the pixels per metre there. */
  FVector2D Screen = FVector2D::ZeroVector;
  float PixelsPerMetre = 0.f;
};

/** The result of ClampUnitPlate: the offset to add and the box at the new place. */
struct FCyberlanePlateClamp {
  FVector2D Offset = FVector2D::ZeroVector;
  FSlateRect Box = FSlateRect(0.f, 0.f, 0.f, 0.f);
};

/** The plates of one interface (one per FCyberlaneUiContext). */
class FCyberlanePlateLayout {
public:
  /** The plate layout of the context's interface, made at the first call. */
  static FCyberlanePlateLayout& Of(const FCyberlaneUiContext& Context);

  /**
   * Steps 1 to 3 for the frame's bars (structures first, then units by priority ascending and id ascending, as
   * WorldBars visits them): a plate per visible bar, the separation, the smoothing. Called once per frame by
   * WorldBars in its update; the context holds the frame and projects the points.
   */
  void Layout(const FCyberlaneUiContext& Context, TConstArrayView<FCyberlanePlateBar> Bars);

  /** The plate of a bar of the last Layout, or nullptr: not visible, so no bar, no tag and no row. */
  const FCyberlanePlate* PlateOf(bool bStructure, int32 Id) const;

  /** The obstacle list of the last Layout: FixedBounds, the own body, the personal numbers' boxes, every plate's box. */
  TConstArrayView<FSlateRect> Obstacles() const;

  /** CombatNumbers' personal boxes of this frame; they join the next Layout's obstacle list (step 1.10). */
  void SetPersonalBoxes(TConstArrayView<FSlateRect> Boxes);
  /** The boxes CombatNumbers handed in last (CreditFloats keeps its gold texts clear of them). */
  TConstArrayView<FSlateRect> Personal() const { return PersonalBoxes; }

  /** "ClampUnitPlate": the nearest place of a plate inside the viewport (W x H) that is clear of Hud. */
  static FCyberlanePlateClamp ClampUnitPlate(float X, float Y, float Half, float Above, float Below, float W, float H, TConstArrayView<FSlateRect> Hud,
                                             float Margin = 2.f);

  /**
   * "AttachedPlate", for a secondary label that must stay near its anchor (ObjectiveLabels): the vertical shift
   * that places it, its box added to Occupied; false when it has no place (the label is not shown). The first
   * Fixed boxes of Occupied are the fixed ones an essential label also avoids.
   */
  static bool AttachedPlate(float X, float Y, float Half, float Above, float Below, float H, float Limit, TArray<FSlateRect>& Occupied, int32 Fixed,
                            bool bEssential, float& OutShift);

private:
  struct FKey {
    bool bStructure = false;
    int32 Id = 0;
    bool operator==(const FKey& Other) const { return bStructure == Other.bStructure && Id == Other.Id; }
    friend uint32 GetTypeHash(const FKey& Key) { return HashCombine(::GetTypeHash(Key.Id), ::GetTypeHash(Key.bStructure)); }
  };
  /** What a plate keeps between frames: its smoothed offset with the anchor it belonged to, and the side it chose. */
  struct FMemory {
    FVector2D Offset = FVector2D::ZeroVector;
    FVector2D Anchor = FVector2D::ZeroVector;
    int32 Side = 0;  // -1 up, +1 down, 0 none
    bool bSeen = false;
  };

  TMap<FKey, FCyberlanePlate> Plates;
  TMap<FKey, FMemory> Remembered;
  TArray<FSlateRect> ObstacleList;
  TArray<FSlateRect> PersonalBoxes;
};
