// The minimap at the bottom right: its head, its layers, drag to look and right click to move.
// Design: docs/unreal/modules/ui/hud.md, section Minimap.cpp. Browser reference: game/minimap.ts:25-79,
// game/hud/minimapCanvas.ts:22-160, game/hud/minimapObjectives.ts:4-80, ui/hud.css:216-226.
//
// Ground and fog are two small textures (one texel per cell, drawn smoothed): the ground is made when the map
// changes, the fog is written again when the view's fog revision moved. Everything else is drawn every frame.
#include "Minimap.h"

#include "Engine/Texture2D.h"
#include "HudDialog.h"
#include "HudElement.h"
#include "TextureResource.h"
#include "TransientLayout.h"
#include "UObject/StrongObjectPtr.h"

namespace Minimap {

using namespace CyberlaneHudPaint;

// hud.css:216-226, in HUD units.
constexpr float DockWidth = 220.f;
constexpr float FramePad = 7.f;
constexpr float HeadPadBottom = 6.f;
constexpr float HeadPadTop = 1.f, HeadPadX = 3.f;  // px
constexpr float HeadIcon = 11.f;
constexpr float LabelLine = 1.2f;
constexpr float Bezel = 10.f;
constexpr float FrameBorder = 1.f;
/** The browser drew the map on a canvas this wide; the sheet's mark sizes are its pixels. */
constexpr float SheetWidth = 280.f;

// The sheet's colours of the picture (minimapCanvas.ts, minimapObjectives.ts).
const FColor GroundOpen(54, 70, 91), GroundClosed(12, 20, 32), FogInk(5, 9, 15);
constexpr float FogDarkest = 138.f;
const FLinearColor LaneLine = FLinearColor(FColor(168, 220, 255)).CopyWithNewOpacity(0.23f);
constexpr float LaneWidth = 1.1f;
const FLinearColor CoverFill = FLinearColor(FColor(40, 110, 100)).CopyWithNewOpacity(0.5f);
constexpr float BaseOpacity = 0.12f;
// The home area inside the plaza (healing, shop): a second, denser disc and a line on its edge.
constexpr float HomeOpacity = 0.20f;
constexpr float HomeEdgeOpacity = 0.75f;
constexpr float HomeEdgeLine = 1.1f;
const FLinearColor Back = FLinearColor(FColor(5, 7, 11)).CopyWithNewOpacity(0.88f);
constexpr float DownOpacity = 0.35f;
constexpr float FootprintOpacity = 0.72f;
constexpr float AwayOpacity = 0.55f;
// Sizes in sheet pixels.
constexpr float GateHalf = 4.f, CoreRadius = 5.5f, NodeRadius = 3.f;
constexpr float DroneSide = 2.f;
constexpr float OperativeRadius = 3.8f, OperativeEdge = 1.2f;
constexpr float OwnRadius = 4.7f, OwnEdge = 1.7f;
constexpr float MarkLine = 1.25f;
constexpr float RelayRadius = 6.5f, RelayArc = 8.6f, RelayArcLine = 2.f, RelayDash = 2.f, LeastArc = 0.02f;
constexpr float WreckerSide = 10.f, WreckerCore = 4.8f;
constexpr float PickupSide = 7.2f, PickupCore = 4.8f, PickupDropped = 4.6f;
constexpr float MechSide = 7.f, MechFrame = 11.f;
constexpr float TimerSize = 10.f, TimerTop = 8.f, TimerHeight = 12.f, TimerPad = 4.f;
// Rings: two circles per ring, the second this share of the life behind.
constexpr double RingLife = 2.4;
constexpr float RingLag = 0.35f, RingStart = 4.f, RingGrowth = 18.f, RingOpacity = 0.9f, RingLine = 1.5f;

struct FBlip {
  cl::view::BlipKind Kind;
  FVector2D At;  // sheet pixels
  FLinearColor Colour;
  FLinearColor Capture;
  FCyberlaneHudText Timer;
  float Progress = 0.f;
  // Structures: 0 core, 1 gate, 2 node. Marks: what their sheet row needs.
  uint8 Shape = 2;
  bool bDown = false, bLocked = false, bFighting = false, bUp = false, bDropped = false, bCapturing = false;
};

struct FRing {
  FVector2D At;
  FLinearColor Colour;
  float Age = 0.f;  // share of the life
};

struct FBaseDisc {
  FVector2D At;
  float Radius = 0.f;
  FLinearColor Colour;
  /** Above 0: a ring from here to Radius (the home area's edge). */
  float Inner = 0.f;
};

/** The dock's map frame for a map of this size. */
FSlateRect FrameBoxFor(const FCyberlaneUiContext& Context, float MapWidth, float MapHeight) {
  if (MapWidth <= 0.f || MapHeight <= 0.f) return FSlateRect(0.f, 0.f, 0.f, 0.f);
  const FCyberlaneUiScale& Scale = Context.Scale;
  const float U = Scale.Unit;
  const float Width = DockWidth * U;
  const float Picture = Width - (FramePad * U + FrameBorder) * 2.f;
  const float Head = HeadPadTop + FMath::Max(Scale.Micro * LabelLine, HeadIcon * U) + HeadPadBottom * U;
  const float Height = (FramePad * U + FrameBorder) * 2.f + Head + Picture * MapHeight / MapWidth;
  const float Right = static_cast<float>(Context.Viewport.X) - Scale.Edge, Bottom = static_cast<float>(Context.Viewport.Y) - Scale.Edge;
  return FSlateRect(Right - Width, Bottom - Height, Right, Bottom);
}

UTexture2D* MakeTexture(int32 Columns, int32 Rows) {
  UTexture2D* Texture = UTexture2D::CreateTransient(Columns, Rows, PF_B8G8R8A8);
  if (!Texture) return nullptr;
  Texture->SRGB = true;
  Texture->Filter = TF_Bilinear;
  Texture->AddressX = TA_Clamp;
  Texture->AddressY = TA_Clamp;
  Texture->NeverStream = true;
  return Texture;
}

/** Writes the texels (BGRA) into the texture's first mip and hands it to the renderer. */
template <typename TexelAt>
void WriteTexture(UTexture2D& Texture, int32 Count, TexelAt Texel) {
  FTexture2DMipMap& Mip = Texture.GetPlatformData()->Mips[0];
  FColor* Texels = static_cast<FColor*>(Mip.BulkData.Lock(LOCK_READ_WRITE));
  for (int32 Index = 0; Index < Count; ++Index) Texels[Index] = Texel(Index);
  Mip.BulkData.Unlock();
  Texture.UpdateResource();
}

class SElement final : public SCyberlaneHudElement {
public:
  void Construct(const FArguments& InArgs, const FCyberlaneUiContext& InContext) {
    SCyberlaneHudElement::Construct(InArgs, InContext);
    MapIcon = CyberlaneIcon::Find(ECyberlaneIconFamily::Line, FStringView(TEXT("map")));
    // The map takes the pointer; the frame around it lets it through.
    SetVisibility(EVisibility::Visible);
  }

  virtual void Take(const FCyberlaneUiContext& InContext) override {
    const cl::view::Frame& Frame = *InContext.Frame;
    const cl::view::World* World = Frame.world;
    MapSize = World ? FVector2D(World->width, World->height) : FVector2D(Frame.map.width, Frame.map.height);
    Box = FrameBoxFor(InContext, MapSize.X, MapSize.Y);
    FCyberlaneTransientLayout::Of(InContext).ReportFixed(ECyberlaneFixedPanel::MinimapDock, Box);
    if (Box.Right <= Box.Left) return;
    const cl::view::Text DisplayName = World && !World->name.empty() ? World->name : Frame.loading.mapName.empty() ? Frame.map.id : Frame.loading.mapName;
    Name.Set(DisplayName, true);
    const float PerMetre = SheetWidth / static_cast<float>(MapSize.X);
    const cl::view::Team Own = Frame.self.team;
    const FCyberlaneUiStyle& Style = *InContext.Style;

    // Prefer the baked top-down minimap texture (/Game/UI/Minimaps/<id>) when cooked; fall back to the walkable grid.
    const cl::view::Text RawId = World && !World->map.empty() ? World->map : Frame.map.id;
    const FString NextMapId = FString(UTF8_TO_TCHAR(std::string(RawId).c_str())).ToLower();
    if (!NextMapId.IsEmpty() && NextMapId != BakedMapId) {
      BakedMapId = NextMapId;
      const FString AssetPath = FString::Printf(TEXT("/Game/UI/Minimaps/%s.%s"), *BakedMapId, *BakedMapId);
      UTexture2D* Loaded = LoadObject<UTexture2D>(nullptr, *AssetPath, nullptr, LOAD_NoWarn | LOAD_Quiet);
      BakedMap.Reset(Loaded);
      if (BakedMap.IsValid()) {
        BakedBrush.SetResourceObject(BakedMap.Get());
        BakedBrush.ImageSize = FVector2D(BakedMap->GetSizeX(), BakedMap->GetSizeY());
      } else {
        BakedBrush.SetResourceObject(nullptr);
      }
    }

    if (World && (World->revision != GroundRevision || (!BakedMap.IsValid() && !Ground.IsValid()))) {
      GroundRevision = World->revision;
      if (!BakedMap.IsValid() && World->cols > 0 && World->rows > 0 && static_cast<int32>(World->open.size()) >= World->cols * World->rows) {
        Ground.Reset(MakeTexture(World->cols, World->rows));
        if (Ground.IsValid()) {
          WriteTexture(*Ground, World->cols * World->rows, [World](int32 Index) { return World->open[Index] == 1 ? GroundOpen : GroundClosed; });
          GroundBrush.SetResourceObject(Ground.Get());
          GroundBrush.ImageSize = FVector2D(World->cols, World->rows);
        }
      }
      Lanes.Reset();
      for (const cl::view::LanePath& Lane : World->lanes) {
        TArray<FVector2D> Points;
        Points.Reserve(static_cast<int32>(Lane.waypoints.size()));
        for (const cl::view::Vec2& Point : Lane.waypoints) Points.Add(FVector2D(Point.x, Point.y) * PerMetre);
        if (Points.Num() >= 2) Lanes.Add(MoveTemp(Points));
      }
      Cover.Reset();
      for (const cl::view::BrushBed& Bed : World->brush) {
        Cover.Add(FSlateRect((Bed.pos.x - Bed.width * 0.5f) * PerMetre, (Bed.pos.y - Bed.depth * 0.5f) * PerMetre, (Bed.pos.x + Bed.width * 0.5f) * PerMetre,
                             (Bed.pos.y + Bed.depth * 0.5f) * PerMetre));
      }
      Bases.Reset();
      for (const cl::view::BaseArea& Base : World->bases) {
        Bases.Add({FVector2D(Base.pos.x, Base.pos.y) * PerMetre, Base.radius * PerMetre, Style.TeamColour(Base.team).CopyWithNewOpacity(BaseOpacity)});
        if (Base.homeRadius > 0.f && Base.homeRadius < Base.radius) {
          const FVector2D Home = FVector2D(Base.home.x, Base.home.y) * PerMetre;
          const float HomeRadius = Base.homeRadius * PerMetre;
          Bases.Add({Home, HomeRadius, Style.TeamColour(Base.team).CopyWithNewOpacity(HomeOpacity)});
          Bases.Add({Home, HomeRadius, Style.TeamColour(Base.team).CopyWithNewOpacity(HomeEdgeOpacity), FMath::Max(0.f, HomeRadius - HomeEdgeLine)});
        }
      }
    }
    const cl::view::Fog& Seen = Frame.fog;
    if (Seen.cols > 0 && Seen.rows > 0 && static_cast<int32>(Seen.value.size()) >= Seen.cols * Seen.rows &&
        (Seen.revision != FogRevision || !Fog.IsValid() || Fog->GetSizeX() != Seen.cols || Fog->GetSizeY() != Seen.rows)) {
      auto Texel = [&Seen](int32 Index) {
        return FColor(FogInk.R, FogInk.G, FogInk.B, static_cast<uint8>(FMath::RoundToInt32((1.f - FMath::Clamp(Seen.value[Index], 0.f, 1.f)) * FogDarkest)));
      };
      const int32 Count = Seen.cols * Seen.rows;
      FogRevision = Seen.revision;
      if (!Fog.IsValid() || Fog->GetSizeX() != Seen.cols || Fog->GetSizeY() != Seen.rows) {
        Fog.Reset(MakeTexture(Seen.cols, Seen.rows));
        if (Fog.IsValid()) {
          WriteTexture(*Fog, Count, Texel);
          FogBrush.SetResourceObject(Fog.Get());
          FogBrush.ImageSize = FVector2D(Seen.cols, Seen.rows);
        }
      } else {
        // The fog eases, so its revision moves in most frames: the texels go to the standing texture, which is not made anew.
        FColor* Texels = static_cast<FColor*>(FMemory::Malloc(Count * sizeof(FColor)));
        for (int32 Index = 0; Index < Count; ++Index) Texels[Index] = Texel(Index);
        Fog->UpdateTextureRegions(0, 1, new FUpdateTextureRegion2D(0, 0, 0, 0, Seen.cols, Seen.rows), Seen.cols * sizeof(FColor), sizeof(FColor),
                                  reinterpret_cast<uint8*>(Texels), [](uint8* Data, const FUpdateTextureRegion2D* Region) {
                                    FMemory::Free(Data);
                                    delete Region;
                                  });
      }
    }

    Blips.SetNum(static_cast<int32>(Frame.hud.minimap.blips.size()), EAllowShrinking::No);
    for (int32 Index = 0; Index < Blips.Num(); ++Index) {
      const cl::view::Blip& From = Frame.hud.minimap.blips[Index];
      FBlip& Blip = Blips[Index];
      Blip.Kind = From.kind;
      Blip.At = FVector2D(From.pos.x, From.pos.y) * PerMetre;
      const bool bObjective = From.kind == cl::view::BlipKind::Relay || From.kind == cl::view::BlipKind::Wrecker;
      Blip.Colour = RelationColour(InContext, From.relation, Own, bObjective ? Style.NeutralHologram : Style.Neutral);
      Blip.Timer.Set(From.timer);
      Blip.bDown = From.down;
      Blip.bLocked = From.locked;
      Blip.bFighting = From.fighting;
      Blip.bDropped = From.dropped;
      Blip.Shape = From.structure == "core" ? 0 : From.structure == "gate" ? 1 : 2;
      Blip.bCapturing = false;
      Blip.bUp = false;
      if (bObjective) {
        // What the mark shows of its objective's state beyond the blip (who captures, whether the Wrecker stands).
        const cl::view::ObjectiveType Type = From.kind == cl::view::BlipKind::Relay ? cl::view::ObjectiveType::Relay : cl::view::ObjectiveType::Wrecker;
        for (const cl::view::Objective& Objective : Frame.objectives) {
          if (Objective.type != Type || FMath::Abs(Objective.pos.x - From.pos.x) > 1.f || FMath::Abs(Objective.pos.y - From.pos.y) > 1.f) continue;
          Blip.bUp = Objective.up;
          Blip.bCapturing = Objective.capturing;
          Blip.Progress = Objective.captureProgress;
          Blip.Capture = RelationColour(InContext, Objective.capturingRelation, Own, Style.NeutralHologram);
          break;
        }
      }
    }
    Rings.Reset();
    for (const cl::view::MapRing& Ring : Frame.hud.minimap.rings) {
      const double Age = (Frame.now - Ring.since) / RingLife;
      if (Age < 0.0 || Age > 1.0 + RingLag) continue;
      Rings.Add({FVector2D(Ring.pos.x, Ring.pos.y) * PerMetre, RelationColour(InContext, Ring.relation, Own, Style.NeutralHologram), static_cast<float>(Age)});
    }
    Footprint = InContext.CameraFootprint();
    for (FVector2D& Point : Footprint) Point *= PerMetre;
  }

private:
  /** The picture's box inside the frame. */
  FSlateRect PictureBox() const {
    const FCyberlaneUiScale& Scale = Context->Scale;
    const float Inset = FramePad * Scale.Unit + FrameBorder;
    const float Width = (Box.Right - Box.Left) - Inset * 2.f;
    const float Height = Width * static_cast<float>(MapSize.Y / MapSize.X);
    const float Bottom = (Box.Bottom - Box.Top) - Inset;
    return FSlateRect(Inset, Bottom - Height, Inset + Width, Bottom);
  }

  virtual void Draw(const FSurface& Canvas) const override {
    const FCyberlaneUiStyle& Style = Canvas.Style();
    const FCyberlaneUiScale& Scale = Canvas.Scale();
    const float U = Scale.Unit;
    const float Hair = Canvas.Hair();
    Frame(Canvas, FSlateRect(0.f, 0.f, Box.Right - Box.Left, Box.Bottom - Box.Top), Bezel * U);
    const FSlateRect Picture = PictureBox();

    // Head: the map's name and the map icon.
    const float HeadMiddle = FramePad * U + FrameBorder + HeadPadTop + FMath::Max(Scale.Micro * LabelLine, HeadIcon * U) * 0.5f;
    Text(Canvas, FVector2D(Picture.Left + HeadPadX, HeadMiddle), *Name, FInk(Style.HudLabel(Scale.Micro), Style.HudInkSoft), EAlign::Start, EAlign::Centre);
    const float IconSide = HeadIcon * U;
    Icon(Canvas, FSlateRect(Picture.Right - HeadPadX - IconSide, HeadMiddle - IconSide * 0.5f, Picture.Right - HeadPadX, HeadMiddle + IconSide * 0.5f), MapIcon, Style.CAccent);

    // The picture's outline, and the alloy line under it.
    Border(Canvas, Picture.ExtendBy(Hair), Style.TerminalSeam);
    Fill(Canvas, FSlateRect(Picture.Left - Hair, Picture.Bottom + Hair, Picture.Right + Hair, Picture.Bottom + Hair * 2.f), Style.AlloyEdge);

    // From here on the surface is the picture: lengths are the sheet's pixels of a 280 px wide map.
    const float K = (Picture.Right - Picture.Left) / SheetWidth;
    const FGeometry Sheet = Canvas.Geometry.MakeChild(FVector2f(SheetWidth, SheetWidth * static_cast<float>(MapSize.Y / MapSize.X)),
                                                      FSlateLayoutTransform(K, FVector2f(Picture.Left, Picture.Top)));
    const FSurface Map{Canvas.Out, Canvas.Layer, Sheet, Canvas.Context, Canvas.Opacity};
    // Nothing of the map is drawn outside its picture (the camera's view near an edge, a ring, a timer).
    TOptional<CyberlaneHudDialog::FClip> Clip;
    Clip.Emplace(Canvas, Picture);
    const FSlateRect Whole(0.f, 0.f, SheetWidth, SheetWidth * static_cast<float>(MapSize.Y / MapSize.X));
    // 1 Ground (baked level map when available, else walkable grid), 2 lanes, 3 cover, 4 bases, 5 fog.
    if (BakedMap.IsValid()) {
      Image(Map, Whole, BakedBrush);
    } else if (Ground.IsValid()) {
      Image(Map, Whole, GroundBrush);
    } else {
      Fill(Map, Whole, FLinearColor(GroundClosed));
    }
    Map.Lift();
    for (const TArray<FVector2D>& Lane : Lanes) Line(Map, Lane, LaneLine, LaneWidth);
    Map.Lift();
    {
      FMesh Mesh(Map);
      for (const FSlateRect& Bed : Cover) Mesh.Quad(Bed, CoverFill, false);
      Mesh.Draw();
    }
    Map.Lift();
    {
      FMesh Mesh(Map);
      for (const FBaseDisc& Base : Bases) {
        if (Base.Inner > 0.f) Mesh.Disc(Base.At, Base.Radius, Base.Colour, Base.Inner, 0.f, 1.f);
        else Mesh.Disc(Base.At, Base.Radius, Base.Colour);
      }
      Mesh.Draw();
    }
    Map.Lift();
    if (Fog.IsValid()) Image(Map, Whole, FogBrush);
    Map.Lift();

    // 6 Structures, 8 Drones, 9 pickups and mechs: flat shapes in one mesh, in the sheet's order.
    {
      FMesh Mesh(Map);
      auto Diamond = [&](const FVector2D& At, float Radius, const FLinearColor& Colour) {
        const FVector2D Points[] = {At + FVector2D(0, -Radius), At + FVector2D(Radius, 0), At + FVector2D(0, Radius), At + FVector2D(-Radius, 0)};
        Mesh.Convex(Points, Colour);
      };
      auto Square = [&](const FVector2D& At, float Side, const FLinearColor& Colour) {
        Mesh.Quad(FSlateRect(At.X - Side * 0.5f, At.Y - Side * 0.5f, At.X + Side * 0.5f, At.Y + Side * 0.5f), Colour, false);
      };
      for (const FBlip& Blip : Blips) {
        if (Blip.Kind != cl::view::BlipKind::Structure) continue;
        const float Opacity = Blip.bDown ? DownOpacity : 1.f;
        const FLinearColor Edge = Style.HudInset.CopyWithNewOpacity(Opacity), Colour = Blip.Colour.CopyWithNewOpacity(Opacity);
        if (Blip.Shape == 1) {
          Square(Blip.At, GateHalf * 2.f + 1.f, Edge);
          Square(Blip.At, GateHalf * 2.f - 1.f, Colour);
        } else {
          const float Radius = Blip.Shape == 0 ? CoreRadius : NodeRadius;
          Diamond(Blip.At, Radius + 0.7f, Edge);
          Diamond(Blip.At, Radius - 0.7f, Colour);
        }
      }
      for (const FBlip& Blip : Blips) {
        if (Blip.Kind == cl::view::BlipKind::Wrecker) {
          const FLinearColor Line = Blip.bFighting ? Style.CBad : Blip.bUp ? Style.NeutralHologram : Style.NeutralHologram.CopyWithNewOpacity(AwayOpacity);
          Diamond(Blip.At, (WreckerSide + MarkLine) * UE_INV_SQRT_2, Line);
          Diamond(Blip.At, (WreckerSide - MarkLine) * UE_INV_SQRT_2, Back.CopyWithNewOpacity(1.f));
          if (Blip.bUp) Diamond(Blip.At, WreckerCore * UE_INV_SQRT_2, Line);
        } else if (Blip.Kind == cl::view::BlipKind::Relay) {
          Mesh.Disc(Blip.At, RelayRadius, Back);
          const FVector2D Points[] = {Blip.At + FVector2D(0, -4.3), Blip.At + FVector2D(3.1, 3.5), Blip.At + FVector2D(-3.1, 3.5)};
          Mesh.Convex(Points, Blip.Colour);
          if (Blip.bCapturing) Mesh.Disc(Blip.At, RelayArc + RelayArcLine * 0.5f, Blip.Capture, RelayArc - RelayArcLine * 0.5f, 0.f, FMath::Max(LeastArc, Blip.Progress));
        }
      }
      for (const FBlip& Blip : Blips)
        if (Blip.Kind == cl::view::BlipKind::Drone) Square(Blip.At, DroneSide, Blip.Colour);
      for (const FBlip& Blip : Blips) {
        if (Blip.Kind == cl::view::BlipKind::Pickup) {
          Diamond(Blip.At, PickupSide * UE_INV_SQRT_2, Back);
          if (Blip.bDropped) {
            Diamond(Blip.At, (PickupDropped + MarkLine) * UE_INV_SQRT_2, Style.NeutralHologram);
            Diamond(Blip.At, (PickupDropped - MarkLine) * UE_INV_SQRT_2, Back.CopyWithNewOpacity(1.f));
          } else {
            Diamond(Blip.At, PickupCore * UE_INV_SQRT_2, Style.NeutralHologram);
          }
        } else if (Blip.Kind == cl::view::BlipKind::Mech) {
          Square(Blip.At, MechSide, Blip.Colour);
        }
      }
      // 10 Operatives, 12 the own Operative: a disc with its edge.
      for (const FBlip& Blip : Blips) {
        if (Blip.Kind == cl::view::BlipKind::Operative) {
          Mesh.Disc(Blip.At, OperativeRadius + OperativeEdge * 0.5f, Style.HudInset);
          Mesh.Disc(Blip.At, OperativeRadius - OperativeEdge * 0.5f, Blip.Colour);
        }
      }
      Mesh.Draw();
    }
    Map.Lift();
    for (const FBlip& Blip : Blips) {
      if (Blip.Kind == cl::view::BlipKind::Relay) {
        Circle(Map, Blip.At, RelayRadius, Blip.Colour, MarkLine, Blip.bLocked ? RelayDash : 0.f);
      } else if (Blip.Kind == cl::view::BlipKind::Mech) {
        const float Half = MechFrame * 0.5f;
        const FVector2D Points[] = {Blip.At + FVector2D(-Half, -Half), Blip.At + FVector2D(Half, -Half), Blip.At + FVector2D(Half, Half), Blip.At + FVector2D(-Half, Half),
                                    Blip.At + FVector2D(-Half, -Half)};
        Line(Map, Points, Style.NeutralHologram, MarkLine);
      }
    }
    // 11 The camera's view on the ground.
    if (Footprint.Num() >= 3) {
      TArray<FVector2D, TInlineAllocator<8>> Closed(Footprint);
      Closed.Add(Footprint[0]);
      Line(Map, Closed, Style.NeutralHologram.CopyWithNewOpacity(FootprintOpacity), 1.f);
    }
    Map.Lift();
    {
      FMesh Mesh(Map);
      for (const FBlip& Blip : Blips) {
        if (Blip.Kind != cl::view::BlipKind::Self) continue;
        Mesh.Disc(Blip.At, OwnRadius + OwnEdge * 0.5f, Style.NeutralHologram);
        Mesh.Disc(Blip.At, OwnRadius - OwnEdge * 0.5f, Blip.Colour);
      }
      Mesh.Draw();
    }
    // 13 Rings: two circles per ring, the second behind the first.
    for (const FRing& Ring : Rings) {
      for (const float Lag : {0.f, RingLag}) {
        const float P = Ring.Age - Lag;
        if (P < 0.f || P > 1.f) continue;
        Circle(Map, Ring.At, RingStart + RingGrowth * P, Ring.Colour.CopyWithNewOpacity((1.f - P) * RingOpacity), RingLine);
      }
    }
    // Timers under the objective marks.
    Map.Lift();
    const FInk TimerInk(Style.Text(TimerSize, 700), Style.NeutralHologram);
    for (const FBlip& Blip : Blips) {
      if (Blip.Timer.IsEmpty()) continue;
      const float Width = Measure(TimerInk.Font, *Blip.Timer, Map.PixelScale()).X + TimerPad;
      Fill(Map, FSlateRect(Blip.At.X - Width * 0.5f, Blip.At.Y + TimerTop, Blip.At.X + Width * 0.5f, Blip.At.Y + TimerTop + TimerHeight), Back);
    }
    Map.Lift();
    for (const FBlip& Blip : Blips) {
      if (!Blip.Timer.IsEmpty()) Text(Map, FVector2D(Blip.At.X, Blip.At.Y + TimerTop + TimerHeight * 0.5f), *Blip.Timer, TimerInk, EAlign::Centre, EAlign::Centre);
    }
    // 14 The inner border along the picture's edge.
    Clip.Reset();
    Map.Lift();
    Canvas.Layer = Map.Layer;
    Border(Canvas, Picture, Style.HudBorder);
    Canvas.Lift();
  }

  /** The map point under a local point of the element; false outside the picture (unless bClamp: a drag that left it). */
  bool MapPointAt(const FVector2D& Local, bool bClamp, cl::view::Vec2& Out) const {
    if (MapSize.X <= 0.0 || Box.Right <= Box.Left) return false;
    const FSlateRect Picture = PictureBox();
    const bool bInside = Local.X >= Picture.Left && Local.X < Picture.Right && Local.Y >= Picture.Top && Local.Y < Picture.Bottom;
    if (!bInside && !bClamp) return false;
    Out.x = static_cast<float>((Local.X - Picture.Left) * MapSize.X / (Picture.Right - Picture.Left));
    Out.y = static_cast<float>((Local.Y - Picture.Top) * MapSize.Y / (Picture.Bottom - Picture.Top));
    return true;
  }

  virtual FReply OnMouseButtonDown(const FGeometry& Geometry, const FPointerEvent& Event) override {
    cl::view::Vec2 Point;
    if (!MapPointAt(Geometry.AbsoluteToLocal(Event.GetScreenSpacePosition()), false, Point)) return FReply::Unhandled();
    if (Event.GetEffectingButton() == EKeys::RightMouseButton) {
      Context->Send(cl::view::MinimapMove{Point});
      return FReply::Handled();
    }
    if (Event.GetEffectingButton() != EKeys::LeftMouseButton) return FReply::Handled();
    bLooking = true;
    Context->LookAt(Point.x, Point.y);
    return FReply::Handled().CaptureMouse(SharedThis(this));
  }

  /** While the left button is held the camera keeps looking at the point under the pointer, also outside the map. */
  virtual FReply OnMouseMove(const FGeometry& Geometry, const FPointerEvent& Event) override {
    cl::view::Vec2 Point;
    if (!bLooking || !MapPointAt(Geometry.AbsoluteToLocal(Event.GetScreenSpacePosition()), true, Point)) return FReply::Unhandled();
    Context->LookAt(Point.x, Point.y);
    return FReply::Handled();
  }

  virtual FReply OnMouseButtonUp(const FGeometry& Geometry, const FPointerEvent& Event) override {
    cl::view::Vec2 Point;
    const bool bOnMap = MapPointAt(Geometry.AbsoluteToLocal(Event.GetScreenSpacePosition()), false, Point);
    if (Event.GetEffectingButton() == EKeys::LeftMouseButton && bLooking) {
      bLooking = false;
      return FReply::Handled().ReleaseMouseCapture();
    }
    // A release over the map never reaches the field either.
    return bOnMap ? FReply::Handled() : FReply::Unhandled();
  }

  virtual void OnMouseCaptureLost(const FCaptureLostEvent& Event) override {
    SCyberlaneHudElement::OnMouseCaptureLost(Event);
    bLooking = false;
  }

  FCyberlaneHudText Name;
  CyberlaneIcon::FGlyph MapIcon;
  FVector2D MapSize = FVector2D::ZeroVector;
  FString BakedMapId;
  TStrongObjectPtr<UTexture2D> BakedMap, Ground, Fog;
  FSlateBrush BakedBrush, GroundBrush, FogBrush;
  uint32 GroundRevision = MAX_uint32, FogRevision = MAX_uint32;
  TArray<TArray<FVector2D>> Lanes;
  TArray<FSlateRect> Cover;
  TArray<FBaseDisc> Bases;
  TArray<FBlip> Blips;
  TArray<FRing> Rings;
  TArray<FVector2D> Footprint;
  bool bLooking = false;
};

}  // namespace Minimap

FSlateRect CyberlaneMinimap::FrameBox(const FCyberlaneUiContext& Context) {
  if (!Context.Frame) return FSlateRect(0.f, 0.f, 0.f, 0.f);
  const cl::view::World* World = Context.Frame->world;
  return Minimap::FrameBoxFor(Context, World ? World->width : Context.Frame->map.width, World ? World->height : Context.Frame->map.height);
}

CYBERLANE_REGISTER(Screen, Minimap) {
  Registry.Add(TEXT("Minimap"), CyberlaneHud::Entry<Minimap::SElement>(10, &CyberlaneHud::InMatch));
}

#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCyberlaneMinimapTest, "Cyberlane.UI.Minimap",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FCyberlaneMinimapTest::RunTest(const FString&) {
  using namespace cl::view;

  // 1. FrameBox geometry matches the browser rules at 1920x1080, 3840x2560@2x (1920x1280 Slate) and Backstreet.
  Frame F;
  F.screen = Screen::Match;
  F.map.id = "district";
  F.map.width = 240.f;
  F.map.height = 150.f;
  const FCyberlaneUiContext Ctx1080 = FCyberlaneUiContext::ForPicture(F, FVector2D(1920.0, 1080.0));
  const FSlateRect Box1080 = CyberlaneMinimap::FrameBox(Ctx1080);
  TestTrue(TEXT("1920x1080 right edge"), FMath::IsNearlyEqual(Box1080.Right, 1900.f, 0.1f));
  TestTrue(TEXT("1920x1080 bottom edge"), FMath::IsNearlyEqual(Box1080.Bottom, 1060.f, 0.1f));
  TestTrue(TEXT("1920x1080 dock width 308"), FMath::IsNearlyEqual(Box1080.Right - Box1080.Left, 308.f, 0.1f));

  const FCyberlaneUiContext CtxOwner = FCyberlaneUiContext::ForPicture(F, FVector2D(1920.0, 1280.0));
  const FSlateRect BoxOwner = CyberlaneMinimap::FrameBox(CtxOwner);
  TestTrue(TEXT("3840x2560@2x right edge"), FMath::IsNearlyEqual(BoxOwner.Right, 1900.f, 0.1f));
  TestTrue(TEXT("3840x2560@2x bottom edge"), FMath::IsNearlyEqual(BoxOwner.Bottom, 1260.f, 0.1f));
  TestTrue(TEXT("3840x2560@2x height matches 1080"), FMath::IsNearlyEqual(BoxOwner.Bottom - BoxOwner.Top, Box1080.Bottom - Box1080.Top, 0.1f));

  // 2. Taking a full Frame::world (grid, lanes, cover, bases), Frame::fog, blips and CameraFootprint.
  World W;
  W.map = "unit_test_map";
  W.name = "District";
  W.width = 240.f;
  W.height = 150.f;
  W.revision = 1;
  W.cols = 4;
  W.rows = 2;
  const uint8 OpenCells[8] = {0, 1, 1, 0, 0, 1, 1, 0};
  W.open = List<uint8>(OpenCells, 8);
  const Vec2 LanePts[2] = {{33.f, 61.f}, {207.f, 61.f}};
  const LanePath Lanes[1] = {{List<Vec2>(LanePts, 2)}};
  W.lanes = List<LanePath>(Lanes, 1);
  BrushBed Beds[1];
  Beds[0].pos = Vec2{120.f, 75.f};
  Beds[0].width = 8.4f;
  Beds[0].depth = 4.4f;
  W.brush = List<BrushBed>(Beds, 1);
  const BaseArea Bases[2] = {{Team::A, Vec2{23.f, 75.f}, 20.f, Vec2{12.f, 75.f}, 9.f}, {Team::B, Vec2{217.f, 75.f}, 20.f, Vec2{228.f, 75.f}, 9.f}};
  W.bases = List<BaseArea>(Bases, 2);
  F.world = &W;

  const float FogCells[8] = {1.f, 1.f, 0.f, 0.f, 1.f, 0.5f, 0.f, 0.f};
  F.fog.cols = 4;
  F.fog.rows = 2;
  F.fog.cell = 1.f;
  F.fog.value = List<float>(FogCells, 8);
  F.fog.revision = 1;

  Blip Blips[2];
  Blips[0].kind = BlipKind::Structure;
  Blips[0].relation = Relation::Ally;
  Blips[0].pos = Vec2{23.f, 75.f};
  Blips[0].structure = "core";
  Blips[1].kind = BlipKind::Self;
  Blips[1].relation = Relation::Self;
  Blips[1].pos = Vec2{12.f, 70.f};
  F.hud.minimap.blips = List<Blip>(Blips, 2);

  FCyberlaneUiContext LiveCtx = FCyberlaneUiContext::ForPicture(F, FVector2D(1920.0, 1280.0));
  LiveCtx.Hooks.CameraFootprint = []() {
    return TArray<FVector2D>{FVector2D(5.0, 58.0), FVector2D(35.0, 58.0), FVector2D(30.0, 82.0), FVector2D(10.0, 82.0)};
  };
  const TSharedRef<::Minimap::SElement> Element = SNew(::Minimap::SElement, LiveCtx);
  Element->Take(LiveCtx);
  TestTrue(TEXT("element box matches FrameBox"), Element->GetBox() == BoxOwner);

  // Backstreet has shorter aspect (240 x 82).
  W.map = "backstreet";
  W.width = 240.f;
  W.height = 82.f;
  W.revision = 2;
  const FSlateRect BoxBackstreet = CyberlaneMinimap::FrameBox(LiveCtx);
  TestTrue(TEXT("backstreet minimap is shorter than district"), (BoxBackstreet.Bottom - BoxBackstreet.Top) < (BoxOwner.Bottom - BoxOwner.Top) - 60.f);
  return true;
}
#endif
