// The Integrity bars over units and structures. Design: docs/unreal/modules/ui/hud.md, section WorldBars.cpp.
// Browser reference: game/bars.ts (the bar's shader, here as its geometry), game/units.ts (which unit has which bar).
//
// All bars of a frame are one mesh of coloured boxes over the picture: the sheet's bar is sized in metres and turned
// to the camera, which on the screen is a box of (metres x the plate's pixels per metre) around the bar's projected
// point, moved by its plate's offset. Nothing hides a bar (it is drawn by the interface, over the world). The lost
// band is the view's (Bar::recentLoss, drained by the client); this file runs no clock.
#include "BarMetrics.h"
#include "HudElement.h"
#include "PlateLayout.h"

namespace WorldBars {

using namespace CyberlaneHudPaint;

// The sheet's "Drawing rules": the shader's own colours, in linear light.
const FLinearColor FrameDark(0.035f, 0.043f, 0.075f);
const FLinearColor FrameOwn(0.86f, 0.93f, 1.0f);
const FLinearColor TrackLift(0.03f, 0.035f, 0.06f);
const FLinearColor LostBand(1.0f, 0.97f, 0.92f);
const FLinearColor OwnFill(0.09f, 0.84f, 0.74f);
const FLinearColor MarkDark(0.06f, 0.08f, 0.13f);
const FLinearColor MarkLight(0.92f, 0.98f, 1.0f);
constexpr float TrackShare = 0.16f;
constexpr float FrameOpacity = 0.92f;
/** A dimmed bar (dim 0.45) keeps this much of its opacity: min(1, dim x 1.8). */
constexpr float DimToOpacity = 1.8f;
constexpr float DimmedStructure = 0.45f;
/** The lighter upper band of the fill starts at this height of the bar (from its bottom) and is this much whiter. */
constexpr float LightBandFrom = 0.56f;
constexpr float LightBandWhite = 0.28f;
/** The own bar keeps the team colour in a strip up to this height. */
constexpr float OwnStripTo = 0.21f;
/** The own bar's diamond: centre along the bar, slope, and the two sizes (each full up to and gone at). */
constexpr float MarkAt = 0.068f;
constexpr float MarkSlope = 11.f;
constexpr float MarkDarkSize = 0.6f;
constexpr float MarkLightSize = 0.38f;
/** Dividers: over the fill only, up to this height, at this strength, about two pixels wide. */
constexpr float DividerTo = 0.62f;
constexpr float DividerStrength = 0.8f;
constexpr float DividerPixels = 2.f;
constexpr float LastHitPixels = 3.f;
/** A structure's bar keeps this many units x ws from the left and right edge. */
constexpr float StructureMargin = 12.f;
constexpr int32 MostBars = 320;

struct FBar {
  /** The inner bar on the screen, and the frame's width around it. */
  FSlateRect Inner;
  float Frame = 0.f;
  /** Shares of the bar's width: the fill's and the lost band's right ends, the last-hit mark (0 = none). */
  float Fill = 0.f;
  float Lost = 0.f;
  float LastHit = 0.f;
  int32 Segments = 0;
  FLinearColor Team;
  float Dim = 1.f;
  bool bOwn = false;
};

FLinearColor Scaled(const FLinearColor& Colour, float By) {
  return FLinearColor(Colour.R * By, Colour.G * By, Colour.B * By, Colour.A);
}

FLinearColor Towards(const FLinearColor& From, const FLinearColor& To, float Share) {
  return FLinearColor(FMath::Lerp(From.R, To.R, Share), FMath::Lerp(From.G, To.G, Share), FMath::Lerp(From.B, To.B, Share), From.A);
}

ECyberlanePlateRank RankOf(cl::view::BarRank Rank) {
  switch (Rank) {
    case cl::view::BarRank::Own: return ECyberlanePlateRank::Own;
    case cl::view::BarRank::Focus: return ECyberlanePlateRank::Focus;
    case cl::view::BarRank::Operative: return ECyberlanePlateRank::Operative;
    case cl::view::BarRank::Other: break;
  }
  return ECyberlanePlateRank::Other;
}

class SElement final : public SCyberlaneHudElement {
public:
  virtual void Take(const FCyberlaneUiContext& InContext) override {
    const cl::view::Frame& Frame = *InContext.Frame;
    TakeViewport(InContext);
    Plates.Reset();
    Sources.Reset();
    // Structures first, then units by priority ascending and id ascending (the frame lists both by id).
    for (const cl::view::Structure& Structure : Frame.structures) {
      const CyberlaneHudBars::FSize Size = CyberlaneHudBars::Of(Structure);
      if (!Size.bShown || Plates.Num() >= MostBars) continue;
      FCyberlanePlateBar Plate;
      Plate.Id = Structure.id;
      Plate.bStructure = true;
      Plate.Centre = FVector(Structure.pos.x, Size.Height, Structure.pos.y);
      Plate.Width = Size.Width;
      Plate.bSeparates = true;
      Plates.Add(Plate);
      Sources.Add({&Structure.bar, Size, Structure.team, false});
    }
    const int32 FirstUnit = Plates.Num();
    for (const cl::view::Entity& Entity : Frame.entities) {
      const bool bOwn = Entity.id == Frame.self.entity;
      const CyberlaneHudBars::FSize Size = CyberlaneHudBars::Of(Frame, Entity, bOwn);
      if (!Size.bShown || Plates.Num() >= MostBars) continue;
      FCyberlanePlateBar Plate;
      Plate.Id = Entity.id;
      Plate.bOperative = Entity.kind == cl::view::EntityKind::Operative;
      Plate.Centre = FVector(Entity.pos.x, Size.Height, Entity.pos.y);
      Plate.Width = Size.Width;
      Plate.Rank = RankOf(Entity.bar.rank);
      Plate.bMarksRow = CyberlaneHudBars::HasMarksRow(Entity);
      Plate.bSeparates = Plate.bOperative || Plate.Rank == ECyberlanePlateRank::Focus || Entity.subtype == "wrecker" || Entity.subtype == "mech";
      Plate.Feet = FVector(Entity.pos.x, 0.f, Entity.pos.y);
      Plates.Add(Plate);
      Sources.Add({&Entity.bar, Size, Entity.team, bOwn});
    }
    Order.Reset();
    for (int32 Index = 0; Index < Plates.Num(); ++Index) Order.Add(Index);
    // Stable by rank among the units: the ids stay ascending within a rank.
    Algo::StableSort(MakeArrayView(Order).RightChop(FirstUnit), [this](int32 A, int32 B) { return Plates[A].Rank < Plates[B].Rank; });
    Sorted.Reset();
    for (int32 Index : Order) Sorted.Add(Plates[Index]);
    FCyberlanePlateLayout& Layout = FCyberlanePlateLayout::Of(InContext);
    Layout.Layout(InContext, Sorted);

    Bars.Reset();
    const float Margin = StructureMargin * InContext.Scale.WorldScale;
    for (int32 Index : Order) {
      const FCyberlanePlateBar& Plate = Plates[Index];
      const FSource& Source = Sources[Index];
      const FCyberlanePlate* Placed = Layout.PlateOf(Plate.bStructure, Plate.Id);
      if (!Placed || Source.Bar->maxIntegrity <= 0.f) continue;
      const float PixelsPerMetre = Placed->PixelsPerMetre;
      float HalfWidth = Source.Size.Width * PixelsPerMetre * 0.5f;
      const float HalfHeight = Source.Size.Thickness * PixelsPerMetre * 0.5f;
      float Frame_ = CyberlaneHudBars::FrameMetres * PixelsPerMetre;
      FVector2D Centre = Placed->Screen + Placed->Offset;
      if (Plate.bStructure) {
        // Kept inside the viewport sideways; a bar wider than the room between the margins is narrowed to it.
        const float Room = FMath::Max(0.f, static_cast<float>(InContext.Viewport.X) * 0.5f - Margin);
        const float Outer = FMath::Min(HalfWidth + Frame_, Room);
        HalfWidth = FMath::Max(0.f, Outer - Frame_);
        Centre.X = FMath::Clamp(Centre.X, static_cast<double>(Margin + Outer), FMath::Max(Margin + Outer, InContext.Viewport.X - Margin - Outer));
      }
      FBar Bar;
      Bar.Inner = FSlateRect(Centre.X - HalfWidth, Centre.Y - HalfHeight, Centre.X + HalfWidth, Centre.Y + HalfHeight);
      Bar.Frame = Frame_;
      Bar.Fill = FMath::Clamp(Source.Bar->integrity / Source.Bar->maxIntegrity, 0.f, 1.f);
      Bar.Lost = FMath::Clamp((Source.Bar->integrity + Source.Bar->recentLoss) / Source.Bar->maxIntegrity, Bar.Fill, 1.f);
      Bar.LastHit = Source.Bar->lastHitMark;
      Bar.Segments = Source.Size.bSegments ? Source.Bar->segments : 0;
      Bar.Team = InContext.Style->TeamColour(Source.Team);
      Bar.Dim = Source.Bar->dimmed ? DimmedStructure : 1.f;
      Bar.bOwn = Source.bOwn;
      Bars.Add(Bar);
    }
    // The frame's bars are read; nothing of it is kept.
    Sources.Reset();
  }

private:
  virtual void Draw(const FSurface& Canvas) const override {
    if (Bars.IsEmpty()) return;
    FMesh Mesh(Canvas);
    const float Pixel = 1.f / FMath::Max(Canvas.PixelScale(), 0.01f);
    for (const FBar& Bar : Bars) {
      const float Opacity = FMath::Min(1.f, Bar.Dim * DimToOpacity);
      const FLinearColor Team = Scaled(Bar.Team, Bar.Dim);
      const FSlateRect& In = Bar.Inner;
      const float Width = In.Right - In.Left, Height = In.Bottom - In.Top;
      auto Across = [&](float Share) { return In.Left + Width * Share; };
      // v runs from the bar's bottom to its top.
      auto Up = [&](float Share) { return In.Bottom - Height * Share; };
      auto Solid = [&](const FLinearColor& Colour) { return Colour.CopyWithNewOpacity(Opacity); };

      Mesh.Quad(In.ExtendBy(Bar.Frame), (Bar.bOwn ? FrameOwn : FrameDark).CopyWithNewOpacity(FrameOpacity * Opacity));
      Mesh.Quad(In, Solid(Scaled(Team, TrackShare) + TrackLift));
      Mesh.Quad(FSlateRect(In.Left, In.Top, Across(Bar.Lost), In.Bottom), Solid(LostBand));
      const float FillRight = Across(Bar.Fill);
      if (Bar.bOwn) {
        Mesh.Quad(FSlateRect(In.Left, In.Top, FillRight, Up(OwnStripTo)), Solid(OwnFill));
        Mesh.Quad(FSlateRect(In.Left, Up(OwnStripTo), FillRight, In.Bottom), Solid(Team));
      } else {
        Mesh.Quad(FSlateRect(In.Left, In.Top, FillRight, Up(LightBandFrom)), Solid(Towards(Team, FLinearColor::White, LightBandWhite * Bar.Dim)));
        Mesh.Quad(FSlateRect(In.Left, Up(LightBandFrom), FillRight, In.Bottom), Solid(Team));
      }
      if (Bar.Segments > 1) {
        const FLinearColor Divider = FrameDark.CopyWithNewOpacity(DividerStrength * Opacity);
        const float Half = DividerPixels * Pixel * 0.5f;
        for (int32 Line = 1; Line < Bar.Segments; ++Line) {
          const float X = Across(static_cast<float>(Line) / Bar.Segments);
          if (X + Half > FillRight) break;
          Mesh.Quad(FSlateRect(X - Half, Up(DividerTo), X + Half, In.Bottom), Divider);
        }
      }
      if (Bar.LastHit > 0.f && Bar.LastHit < 1.f) {
        const float Half = LastHitPixels * Pixel * 0.5f;
        const float X = Across(Bar.LastHit);
        Mesh.Quad(FSlateRect(FMath::Max(In.Left, X - Half), In.Top, FMath::Min(In.Right, X + Half), In.Bottom), Solid(FLinearColor::White));
      }
      if (Bar.bOwn) {
        // The diamond |u - MarkAt| x MarkSlope + |v - 0.5| < size, cut off by the bar's top and bottom.
        auto Diamond = [&](float Size, const FLinearColor& Colour) {
          const float Reach = Size / MarkSlope;
          const float Tall = FMath::Min(Size, 0.5f);
          const float Flat = (Size - Tall) / MarkSlope;
          const FVector2D Points[] = {{Across(MarkAt - Reach), Up(0.5f)},        {Across(MarkAt - Flat), Up(0.5f + Tall)}, {Across(MarkAt + Flat), Up(0.5f + Tall)},
                                      {Across(MarkAt + Reach), Up(0.5f)},        {Across(MarkAt + Flat), Up(0.5f - Tall)}, {Across(MarkAt - Flat), Up(0.5f - Tall)}};
          Mesh.Convex(Points, Solid(Colour));
        };
        Diamond(MarkDarkSize, MarkDark);
        Diamond(MarkLightSize, MarkLight);
      }
    }
    Mesh.Draw();
  }

  /** What a plate is made from, valid during Take only. */
  struct FSource {
    const cl::view::Bar* Bar;
    CyberlaneHudBars::FSize Size;
    cl::view::Team Team;
    bool bOwn;
  };

  // Kept between frames for their storage only.
  TArray<FCyberlanePlateBar> Plates, Sorted;
  TArray<FSource> Sources;
  TArray<int32> Order;
  TArray<FBar> Bars;
};

}  // namespace WorldBars

CYBERLANE_REGISTER(Screen, WorldBars) {
  Registry.Add(TEXT("WorldBars"), CyberlaneHud::Entry<WorldBars::SElement>(0, &CyberlaneHud::InMatch));
}
