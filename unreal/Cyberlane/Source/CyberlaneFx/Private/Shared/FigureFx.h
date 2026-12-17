// What ShotBolt.cpp, HandTrails.cpp and Passives.cpp share of the browser's figureFx/: a figure's bolt and accent,
// who an event's actor is, which actions have been answered already, and the ribbon that trails and chain arcs are
// drawn with (one material for both, as renderer.ts:71-85).
// docs/unreal/modules/fx/shared.md, "ShotBolt.cpp" ("The ten silhouettes"), "HandTrails.cpp" and "Passives.cpp".
// Browser reference: figureFx/<figure>.ts (accentHex, shot), figureFx/renderer.ts:225-298.
#pragma once

#include "CoreMinimal.h"
#include "CyberlaneFxRuntime.h"
#include "CyberlaneKitRegistry.h"
#include "Runtime/FrameRead.h"

namespace CyberlaneFxFigureFx {
namespace view = cl::view;

/** A figure's bolt (shot.length and shot.width of its profile) and its accent (accentHex): the one table of them. */
struct FSilhouette {
  FName Figure;
  float Style;           // the silhouette of Shaders/Shared/ShotBolt.ush
  double Length, Width;  // metres
  FLinearColor Accent;
};

/** The figure's row; nullptr for anything that is no figure. */
inline const FSilhouette* SilhouetteOf(FName Figure) {
  using CyberlaneFxRead::Hex;
  static const FSilhouette Figures[] = {
      {TEXT("sudo"), 0.f, 3.15, 0.68, Hex(TEXT("ffb482"))},  {TEXT("hush"), 1.f, 1.65, 0.42, Hex(TEXT("ede6d8"))},
      {TEXT("lux"), 2.f, 1.85, 0.40, Hex(TEXT("f5d996"))},   {TEXT("magpie"), 3.f, 1.65, 0.40, Hex(TEXT("f2873d"))},
      {TEXT("volty"), 4.f, 1.80, 0.46, Hex(TEXT("ecffa8"))}, {TEXT("halo"), 5.f, 1.85, 0.44, Hex(TEXT("9ec4ff"))},
      {TEXT("afk"), 6.f, 1.85, 0.40, Hex(TEXT("f08c7a"))},   {TEXT("oma"), 7.f, 1.95, 0.36, Hex(TEXT("aad8ff"))},
      {TEXT("opal"), 8.f, 1.85, 0.42, Hex(TEXT("dccdff"))},  {TEXT("mvp"), 9.f, 1.85, 0.44, Hex(TEXT("ebc76a"))},
  };
  for (const FSilhouette& S : Figures) {
    if (S.Figure == Figure) return &S;
  }
  return nullptr;
}

/** An Operative that acts: its figure's row, its side, and its entity if the frame still lists it. */
struct FActor {
  const FSilhouette* Profile = nullptr;
  view::Team Team = view::Team::Neutral;
  const view::Entity* Entity = nullptr;
};

/**
 * The Operative behind an event's id. One that fell in this frame may be gone from the entities: the roster still
 * names its figure and side. A decoy is not its figure (the dispatch gives it no beats either).
 */
inline bool FindActor(const view::Frame& Frame, view::EntityId Id, FActor& Out) {
  if (Id == view::kNoEntity) return false;
  if (const view::Entity* E = Frame.find(Id)) {
    if (E->kind != view::EntityKind::Operative || E->decoy) return false;
    Out = {SilhouetteOf(CyberlaneFxRead::Name(E->subtype)), E->team, E};
    return Out.Profile != nullptr;
  }
  for (const view::Player& P : Frame.players) {
    if (P.entity != Id) continue;
    Out = {SilhouetteOf(CyberlaneFxRead::Name(P.figure)), P.team, nullptr};
    return Out.Profile != nullptr;
  }
  return false;
}

/** Whether a figure's kit draws one of the shared effects itself (heroFx/registry.ts heroKitReplaces). */
inline bool KitReplaces(FName Figure, FName What) {
  const FCyberlaneKitEntry* Kit = CyberlaneKitRegistry().Find(Figure);
  return Kit && Kit->Replaces.Contains(What);
}

/**
 * The actions a file has answered. The own Operative's release and cast arrive twice, predicted and confirmed, under
 * one action serial: the second is dropped, as the dispatch drops it for the kits' beats (BeatDispatch.cpp, PlayedBefore).
 */
struct FAnswered {
  struct FAction {
    view::EntityId Unit = view::kNoEntity;
    uint32 Serial = 0;
    uint8 Kind = 0;
  };
  static constexpr int32 Remembered = 32;
  FAction Actions[Remembered];
  int32 Next = 0;

  /** True if this action of this kind was seen before; otherwise remembers it. */
  bool Again(view::EntityId Unit, uint32 Serial, uint8 Kind) {
    for (const FAction& Action : Actions) {
      if (Action.Unit == Unit && Action.Serial == Serial && Action.Kind == Kind) return true;
    }
    Actions[Next] = {Unit, Serial, Kind};
    Next = (Next + 1) % Remembered;
    return false;
  }
};

// ---- The ribbon ------------------------------------------------------------------------------------------------------

/** The pool whose material every ribbon is drawn with (Shaders/Shared/Ribbon.ush); HandTrails.cpp registers it. */
inline FName RibbonPool() {
  static const FName Pool(TEXT("shared:ribbon"));
  return Pool;
}

/** renderer.ts:85: trails and arcs over the shared particles and the split bolts (7), under the kits' pools. */
inline constexpr float RibbonOrder = 8.f;
/** The most points one ribbon has (22 segments). */
inline constexpr int32 RibbonPoints = 23;

/** One ribbon of this frame: what Ribbon.ush reads besides the strip's own u and v. */
struct FRibbon {
  double HalfWidth = 0.0;  // centimetres, before the style's own taper
  float Age = 0.f;         // 0..1 of the trail's or the arc's life
  int32 Style = 0;         // 0..5
  FLinearColor Team = FLinearColor::White;
  FLinearColor Accent = FLinearColor::White;
  float Glow = 0.f;        // free: how far the white-hot spine goes over white (the material's Intensity)
};

/**
 * Draws one ribbon for this frame: a strip through `Path` that faces the camera at every point, u = 0 at the first
 * point and 1 at the last (renderer.ts:225-279).
 */
inline void DrawRibbon(FCyberlaneFxRuntime& Fx, const FRibbon& Ribbon, TConstArrayView<FVector> Path) {
  if (Path.Num() < 2) return;
  FCyberlaneFxStrip Strip;
  Strip.Pool = RibbonPool();
  Strip.HalfWidth = static_cast<float>(Ribbon.HalfWidth);
  Strip.Order = RibbonOrder;
  Strip.T = Ribbon.Age;
  Strip.Mode = static_cast<float>(Ribbon.Style);
  Strip.Intensity = Ribbon.Glow;
  Strip.Team = Ribbon.Team;
  Strip.Accent = Ribbon.Accent;
  Fx.Strip(Strip, Path);
}

}  // namespace CyberlaneFxFigureFx
