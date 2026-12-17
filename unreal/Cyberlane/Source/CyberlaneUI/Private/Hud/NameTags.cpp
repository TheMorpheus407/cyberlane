// The player's name over each visible Operative. Design: docs/unreal/modules/ui/hud.md, section NameTags.cpp.
// Browser reference: game/game.ts (updateNames), game/world.css:12-24.
#include "BarMetrics.h"
#include "HudElement.h"
#include "PlateLayout.h"

namespace NameTags {

using namespace CyberlaneHudPaint;

// world.css:12-24, in units of ws unless said.
constexpr float TextSize = 11.f;
constexpr float Tracking = 0.1f;
constexpr float PadTop = 3.f, PadRight = 7.f, PadBottom = 3.f, PadLeft = 6.f;
constexpr float TeamEdge = 3.f;
/** The cut of the top right corner, px (it does not scale). */
constexpr float Cut = 5.f;
/** Metres over the bar's height: the tag's bottom, and what a row of marks between bar and name adds. */
constexpr float OverBar = 0.22f;
constexpr float OverMarks = 0.44f;
constexpr float OperativeHeight = 2.35f;
/** The fills have no token of the style (hud.md gives them as values of this element). */
const FLinearColor Ground = FCyberlaneUiStyle::Hex(TEXT("#090d1a"));
const FLinearColor OwnGround = FCyberlaneUiStyle::Hex(TEXT("#141c34"));
constexpr int32 RankCount = 4;
/** Among the world marks (layer 0 to 9): over the bars and the status rows, under labels and numbers. */
constexpr int32 Layer = 2;

struct FTag {
  FCyberlaneHudText Name;
  /** The tag's bottom centre on the viewport, the plate's offset added. */
  FVector2D Bottom = FVector2D::ZeroVector;
  FSlateRect PlateBox = FSlateRect(0.f, 0.f, 0.f, 0.f);
  ECyberlanePlateRank Rank = ECyberlanePlateRank::Operative;
  cl::view::Team Team = cl::view::Team::Neutral;
  bool bOwn = false;
  bool bShown = false;
  bool bSeen = false;
};

/** Box minus Hole, as up to four boxes appended to Out. */
void Subtract(const FSlateRect& Box, const FSlateRect& Hole, TArray<FSlateRect, TInlineAllocator<8>>& Out) {
  if (Hole.Left >= Box.Right || Hole.Right <= Box.Left || Hole.Top >= Box.Bottom || Hole.Bottom <= Box.Top) {
    Out.Add(Box);
    return;
  }
  const float Top = FMath::Max(Box.Top, Hole.Top), Bottom = FMath::Min(Box.Bottom, Hole.Bottom);
  if (Hole.Top > Box.Top) Out.Emplace(Box.Left, Box.Top, Box.Right, Hole.Top);
  if (Hole.Bottom < Box.Bottom) Out.Emplace(Box.Left, Hole.Bottom, Box.Right, Box.Bottom);
  if (Hole.Left > Box.Left) Out.Emplace(Box.Left, Top, Hole.Left, Bottom);
  if (Hole.Right < Box.Right) Out.Emplace(Hole.Right, Top, Box.Right, Bottom);
}

class SElement final : public SCyberlaneHudElement {
public:
  virtual void Take(const FCyberlaneUiContext& InContext) override {
    const cl::view::Frame& Frame = *InContext.Frame;
    TakeViewport(InContext);
    const FCyberlanePlateLayout& Plates = FCyberlanePlateLayout::Of(InContext);
    for (auto& Entry : Tags) Entry.Value.bSeen = false;
    Protected.Reset();
    for (const cl::view::Entity& Entity : Frame.entities) {
      if (Entity.kind != cl::view::EntityKind::Operative) continue;
      FTag& NameTag = Tags.FindOrAdd(Entity.id);
      NameTag.bSeen = true;
      NameTag.Name.Set(Entity.bar.label, true);
      NameTag.bOwn = Entity.id == Frame.self.entity;
      NameTag.Team = Entity.team;
      const FCyberlanePlate* Plate = Plates.PlateOf(false, Entity.id);
      // No plate this frame (the bar is off the screen): no tag.
      NameTag.bShown = Plate != nullptr && !NameTag.Name.IsEmpty();
      if (!Plate) continue;
      if (Plate->Rank >= ECyberlanePlateRank::Focus) Protected.Add(Plate->Box);
      const bool bMarks = NameTag.bOwn ? Frame.self.alive && !Entity.buffs.empty() : CyberlaneHudBars::HasMarksRow(Entity);
      const float Height = OperativeHeight * CyberlaneHudBars::ChassisSize(Entity) + CyberlaneHudBars::Lift(Entity.subtype) + OverBar + (bMarks ? OverMarks : 0.f);
      FVector2D Screen;
      NameTag.bShown = NameTag.bShown && InContext.ScreenOf(Entity.pos.x, Height, Entity.pos.y, Screen);
      NameTag.Bottom = Screen + Plate->Offset;
      NameTag.PlateBox = Plate->Box;
      NameTag.Rank = Plate->Rank;
    }
    for (auto It = Tags.CreateIterator(); It; ++It)
      if (!It.Value().bSeen) It.RemoveCurrent();
  }

private:
  virtual void Draw(const FSurface& Canvas) const override {
    const FCyberlaneUiStyle& Style = Canvas.Style();
    const float Ws = Canvas.Scale().WorldScale;
    const FSlateFontInfo Font = Style.Text(TextSize * Ws, 700, Tracking);
    const float Height = (TextSize + PadTop + PadBottom) * Ws;
    // A higher priority is drawn over a lower one.
    for (int32 Rank = 0; Rank < RankCount; ++Rank) {
      for (const auto& Entry : Tags) {
        const FTag& NameTag = Entry.Value;
        if (!NameTag.bShown || static_cast<int32>(NameTag.Rank) != Rank) continue;
        const float TextWidth = Measure(Font, *NameTag.Name, Canvas.PixelScale()).X;
        const float Width = (TeamEdge + PadLeft + PadRight) * Ws + TextWidth;
        const FSlateRect Rect(NameTag.Bottom.X - Width * 0.5f, NameTag.Bottom.Y - Height, NameTag.Bottom.X + Width * 0.5f, NameTag.Bottom.Y);
        // A tag below the focus gives way: where it lies over a protected plate that part is not drawn.
        TArray<FSlateRect, TInlineAllocator<8>> Parts, Next;
        Parts.Add(Rect);
        if (NameTag.Rank < ECyberlanePlateRank::Focus) {
          for (const FSlateRect& Hole : Protected) {
            if (Hole == NameTag.PlateBox) continue;
            Next.Reset();
            for (const FSlateRect& Part : Parts) Subtract(Part, Hole, Next);
            Parts = Next;
          }
        }
        const bool bWhole = Parts.Num() == 1 && Parts[0] == Rect;
        for (const FSlateRect& Part : Parts) {
          if (!bWhole) {
            const FGeometry Clip = Canvas.Geometry.MakeChild(FVector2f(Part.Right - Part.Left, Part.Bottom - Part.Top), FSlateLayoutTransform(FVector2f(Part.Left, Part.Top)));
            Canvas.Out.PushClip(FSlateClippingZone(Clip));
          }
          DrawTag(Canvas, NameTag, Rect, Font);
          if (!bWhole) Canvas.Out.PopClip();
        }
      }
      Canvas.Layer += 2;
    }
  }

  void DrawTag(const FSurface& Canvas, const FTag& NameTag, const FSlateRect& Rect, const FSlateFontInfo& Font) const {
    const FCyberlaneUiStyle& Style = Canvas.Style();
    const float Ws = Canvas.Scale().WorldScale;
    const bool bTeam = NameTag.Team != cl::view::Team::Neutral;
    FMesh Mesh(Canvas);
    const FVector2D Outline[] = {{Rect.Left, Rect.Top}, {Rect.Right - Cut, Rect.Top}, {Rect.Right, Rect.Top + Cut}, {Rect.Right, Rect.Bottom}, {Rect.Left, Rect.Bottom}};
    Mesh.Convex(Outline, NameTag.bOwn ? OwnGround : Ground);
    Mesh.Quad(FSlateRect(Rect.Left, Rect.Top, Rect.Left + TeamEdge * Ws, Rect.Bottom), bTeam ? Style.TeamColour(NameTag.Team) : Style.CInk3);
    Mesh.Draw();
    const FLinearColor Ink = NameTag.bOwn ? Style.NameTagInkOwn : NameTag.Team == cl::view::Team::A ? Style.NameTagInkA : NameTag.Team == cl::view::Team::B ? Style.NameTagInkB : Style.CInk;
    const FSurface Above{Canvas.Out, Canvas.Layer + 1, Canvas.Geometry, Canvas.Context, Canvas.Opacity};
    Text(Above, FVector2D(Rect.Left + (TeamEdge + PadLeft) * Ws, (Rect.Top + Rect.Bottom) * 0.5f), *NameTag.Name, FInk(Font, Ink), EAlign::Start, EAlign::Centre);
  }

  TMap<int32, FTag> Tags;
  /** The plate boxes of the own Operative and the focus. */
  TArray<FSlateRect> Protected;
};

}  // namespace NameTags

CYBERLANE_REGISTER(Screen, NameTags) {
  Registry.Add(TEXT("NameTags"), CyberlaneHud::Entry<NameTags::SElement>(NameTags::Layer, &CyberlaneHud::InMatch));
}
