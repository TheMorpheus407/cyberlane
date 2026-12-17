// The announcement of an own ultimate: a banner with the figure's image that slides in from the left while the edges
// of the arena dim, or a small still badge. Design: docs/unreal/modules/ui/hud.md, section CutIn.cpp. Browser
// reference: game/sudoFx/cutIn.ts, game/{hush,lux,opal,volty}Fx/cutInLook.ts.
//
// Sizes are plain pixels. The plate P is a pentagon whose every horizontal cut is a trapezoid, so each of its layers
// (frame, image, sheen, flash) is a small grid of rows across it with the colour, and for the image the picture's
// place, worked out per corner.
#include "HudElement.h"

#include "Common/UiBrushes.h"
#include "Engine/Texture2D.h"
#include "Framework/Application/SlateApplication.h"
#include "Rendering/SlateRenderer.h"
#include "UObject/StrongObjectPtr.h"

namespace CutIn {

using namespace CyberlaneHudPaint;

// ---- The sheet's numbers ------------------------------------------------------------------------------------------
constexpr float Length = 1.15f;                       // seconds, the whole animation
constexpr float BandTopShare = 0.11f, BandWidth = 520.f, BandWidthVw = 38.f, BandLeastWidth = 320.f, BandHeight = 168.f;
constexpr float Rim = 3.f;                            // the frame's top and bottom lines; the image's inset
constexpr float PlateTopRight = 0.93f, PlateKneeY = 0.18f, PlateBottomRight = 0.96f;
const FLinearColor BodyTop = FLinearColor(FColor(14, 10, 24)).CopyWithNewOpacity(0.97f);
const FLinearColor BodyBottom = FLinearColor(FColor(30, 12, 32)).CopyWithNewOpacity(0.97f);
const FLinearColor LuxBodyTop = FLinearColor(FColor(10, 9, 14)).CopyWithNewOpacity(0.97f);
const FLinearColor LuxBodyBottom = FLinearColor(FColor(22, 18, 16)).CopyWithNewOpacity(0.97f);
const FLinearColor LuxRim = FLinearColor(FColor(0xff, 0xf4, 0xe4));
const FLinearColor LuxGlow = FLinearColor(FColor(242, 211, 155)).CopyWithNewOpacity(0.7f);
const FLinearColor LuxFlash = FLinearColor(FColor(0xff, 0xfa, 0xf0));
constexpr float LuxFadeFrom = 0.52f, LuxFadeTo = 0.86f;
constexpr float LuxFlashStart = 0.2f, LuxFlashLength = 0.26f, LuxFlashOpacity = 0.95f;
const FLinearColor BandShadow = FLinearColor(FColor(6, 4, 14)).CopyWithNewOpacity(0.7f);
constexpr float ShadowDrop = 6.f;
const FLinearColor SheenLight = FLinearColor(FColor(255, 244, 224)).CopyWithNewOpacity(0.5f);
constexpr float SheenAngle = 112.f, SheenFrom = 0.30f, SheenPeak = 0.48f, SheenTo = 0.62f;
constexpr float SheenStart = 0.18f, SheenLength = 0.52f, SheenRest = -1.1f, SheenEnd = 1.3f;
const FLinearColor MetaInk = FLinearColor(FColor(10, 6, 20));
constexpr float MetaRight = 0.08f, MetaSolid = 0.94f, MetaMid = 0.82f, MetaMidAt = 0.62f;
constexpr float MetaPadTop = 10.f, MetaPadRight = 18.f, MetaPadBottom = 9.f, MetaPadLeft = 16.f, MetaGap = 12.f;
constexpr float GlyphSide = 34.f, TagSize = 13.f, TagTracking = 0.2f, TitleSize = 34.f, TitleTracking = 0.06f, TitleBelowTag = 3.f;
const FLinearColor TitleShadow = FLinearColor(FColor(8, 6, 14)).CopyWithNewOpacity(0.9f);
constexpr float DriftScaleFrom = 1.12f, DriftScaleTo = 1.04f, DriftFrom = -0.02f, DriftTo = 0.015f;
const FLinearColor DimInk = FLinearColor(FColor(6, 4, 14));
constexpr float DimCentreX = 0.5f, DimCentreY = 0.52f, DimRadiusX = 0.62f, DimRadiusY = 0.58f, DimClearTo = 0.55f, DimDepth = 0.62f;
constexpr float SpinSeconds = 0.65f;
// The badge.
constexpr float BadgeLeft = 24.f, BadgeTop = 104.f, BadgeLength = 0.9f, BadgeGap = 8.f, BadgePadX = 14.f, BadgePadY = 6.f, BadgeTitle = 14.f;
const FLinearColor BadgeFill = FLinearColor(FColor(16, 13, 24)).CopyWithNewOpacity(0.88f);
constexpr float BadgeTeamEdge = 3.f, BadgeAccentEdge = 2.f;
constexpr int32 PlateColumns = 24;

enum class EGlyph : uint8 { Spinner, Flames, LuxEye, Oval, Higgsfield };

/** The per-figure table of the sheet. The image uses the texture's content path; Focus the picture's share cut before the left and top edge. */
struct FLook {
  cl::view::Text Figure;
  const TCHAR* Art;
  FColor Accent;
  FVector2f Focus;
  EGlyph Glyph;
};
// The image's content paths: the pictures are imported below /Game/UI.
constexpr FColor DefaultAccent(0xff, 0xb4, 0x82);
const FLook Looks[] = {
    {"sudo", TEXT("/Game/UI/CutIn/cutin_sudo"), DefaultAccent, {0.5f, 0.4f}, EGlyph::Spinner},
    {"halo", TEXT("/Game/UI/CutIn/cutin_halo"), FColor(0x6f, 0x8d, 0xff), {0.42f, 0.5f}, EGlyph::Spinner},
    {"magpie", TEXT("/Game/UI/Gen/Portraits/magpie"), DefaultAccent, {0.5f, 0.14f}, EGlyph::Spinner},
    {"mvp", TEXT("/Game/UI/CutIn/cutin_mvp"), FColor(0xeb, 0xc7, 0x6a), {0.42f, 0.3f}, EGlyph::Spinner},
    {"afk", TEXT("/Game/UI/CutIn/cutin_afk"), DefaultAccent, {0.5f, 0.4f}, EGlyph::Spinner},
    {"oma", TEXT("/Game/UI/CutIn/cutin_oma"), DefaultAccent, {0.5f, 0.4f}, EGlyph::Spinner},
    {"hush", TEXT("/Game/UI/Gen/Portraits/hush"), FColor(0xed, 0xe6, 0xd8), {0.5f, 0.17f}, EGlyph::Flames},
    {"lux", TEXT("/Game/UI/Gen/Portraits/lux"), FColor(0xf2, 0xd3, 0x9b), {0.5f, 0.11f}, EGlyph::LuxEye},
    {"opal", TEXT("/Game/UI/CutIn/splash_opal"), FColor(0xd9, 0xcc, 0xff), {0.5f, 0.08f}, EGlyph::Oval},
    {"volty", TEXT("/Game/UI/CutIn/cutin_volty"), FColor(0xD1, 0xFE, 0x17), {0.5f, 0.4f}, EGlyph::Higgsfield},
};

// ---- Easing --------------------------------------------------------------------------------------------------------

/** A CSS cubic-bezier(X1, Y1, X2, Y2) at T. */
float Bezier(float X1, float Y1, float X2, float Y2, float T) {
  auto Axis = [](float A, float B, float S) { return 3.f * A * S * (1.f - S) * (1.f - S) + 3.f * B * S * S * (1.f - S) + S * S * S; };
  float Low = 0.f, High = 1.f, S = T;
  for (int32 Step = 0; Step < 16; ++Step) {
    S = (Low + High) * 0.5f;
    (Axis(X1, X2, S) < T ? Low : High) = S;
  }
  return Axis(Y1, Y2, S);
}
float BandEase(float T) { return Bezier(0.22f, 0.9f, 0.25f, 1.f, T); }
float EaseInOut(float T) { return Bezier(0.42f, 0.f, 0.58f, 1.f, T); }
float EaseOut(float T) { return Bezier(0.f, 0.f, 0.58f, 1.f, T); }

struct FKey {
  float At, Value;
};
/** The value between the two keys around T, eased inside the segment. */
float Keyed(TConstArrayView<FKey> Keys, float T, float (*Ease)(float)) {
  if (T <= Keys[0].At) return Keys[0].Value;
  for (int32 Index = 1; Index < Keys.Num(); ++Index) {
    if (T <= Keys[Index].At) {
      const float Share = (T - Keys[Index - 1].At) / (Keys[Index].At - Keys[Index - 1].At);
      return FMath::Lerp(Keys[Index - 1].Value, Keys[Index].Value, Ease(Share));
    }
  }
  return Keys.Last().Value;
}

// ---- The plate -----------------------------------------------------------------------------------------------------

/** The plate's right edge at a height (both as shares of the band's box). */
float PlateRight(float YShare) {
  return YShare <= PlateKneeY ? FMath::Lerp(PlateTopRight, 1.f, YShare / PlateKneeY)
                              : FMath::Lerp(1.f, PlateBottomRight, (YShare - PlateKneeY) / (1.f - PlateKneeY));
}

struct FCorner {
  FLinearColor Colour;
  FVector2f UV = FVector2f::ZeroVector;
};

/**
 * One layer of the plate between two heights of the band: rows cut at the plate's knee, PlateColumns columns from the
 * left edge to the plate's right edge, each corner coloured (and for a picture placed) by At(point in the band's box).
 */
template <typename TAt>
void PlateLayer(const FSurface& Surface, const FSlateRect& Band, float Top, float Bottom, const FSlateResourceHandle& Resource, TAt At) {
  const float Height = Band.Bottom - Band.Top, Width = Band.Right - Band.Left;
  const float Knee = PlateKneeY * Height;
  TArray<float, TInlineAllocator<3>> Rows = {Top};
  if (Knee > Top && Knee < Bottom) Rows.Add(Knee);
  Rows.Add(Bottom);
  TArray<FSlateVertex> Vertices;
  TArray<SlateIndex> Indices;
  Vertices.Reserve(Rows.Num() * (PlateColumns + 1));
  const FSlateRenderTransform& Transform = Surface.Geometry.GetAccumulatedRenderTransform();
  for (float Y : Rows) {
    const float Right = PlateRight(Y / Height) * Width;
    for (int32 Column = 0; Column <= PlateColumns; ++Column) {
      const FVector2f Local(Right * Column / PlateColumns, Y);
      const FCorner Corner = At(Local);
      FLinearColor Colour = Corner.Colour;
      Colour.A *= Surface.Opacity;
      Vertices.Add(FSlateVertex::Make<ESlateVertexRounding::Disabled>(Transform, FVector2f(Band.Left, Band.Top) + Local, Corner.UV, Colour.ToFColorSRGB()));
    }
  }
  const int32 Stride = PlateColumns + 1;
  for (int32 Row = 0; Row + 1 < Rows.Num(); ++Row) {
    for (int32 Column = 0; Column < PlateColumns; ++Column) {
      const SlateIndex A = static_cast<SlateIndex>(Row * Stride + Column), B = A + 1, C = static_cast<SlateIndex>(A + Stride), D = C + 1;
      Indices.Append({A, B, D, A, D, C});
    }
  }
  FSlateDrawElement::MakeCustomVerts(Surface.Out, Surface.Layer, Resource, Vertices, Indices, nullptr, 0, 0);
}

/** Points along a cubic curve (its start not included). */
void Curve(TArray<FVector2D>& Out, FVector2D A, FVector2D B, FVector2D C, FVector2D D) {
  constexpr int32 Steps = 6;
  for (int32 Step = 1; Step <= Steps; ++Step) {
    const double T = static_cast<double>(Step) / Steps, S = 1.0 - T;
    Out.Add(A * (S * S * S) + B * (3.0 * S * S * T) + C * (3.0 * S * T * T) + D * (T * T * T));
  }
}

class SElement final : public SCyberlaneHudElement {
public:
  virtual void Take(const FCyberlaneUiContext& InContext) override {
    const cl::view::Frame& Frame = *InContext.Frame;
    const cl::view::CutIn& Model = Frame.hud.cutIn;
    TakeViewport(InContext);
    if (Figure.Set(Model.figure)) {
      Look = nullptr;
      for (const FLook& Row : Looks)
        if (Row.Figure == Model.figure) Look = &Row;
      // The image is loaded when the figure is first announced and kept while this figure is the last one shown.
      Art.Reset(Look ? LoadObject<UTexture2D>(nullptr, Look->Art, nullptr, LOAD_NoWarn | LOAD_Quiet) : nullptr);
      ArtBrush = FSlateBrush();
      if (Art.IsValid()) {
        ArtBrush.SetResourceObject(Art.Get());
        ArtBrush.ImageSize = FVector2D(Art->GetSizeX(), Art->GetSizeY());
      }
      bLux = Model.figure == "lux";
    }
    if (Tag.Set(Model.tag, true)) {
      // The badge's short tag: the part before "//", then " //".
      int32 Slashes = INDEX_NONE;
      ShortTag = (*Tag).FindChar(TEXT('/'), Slashes) ? (*Tag).Left(Slashes).TrimEnd() + TEXT(" //") : *Tag;
    }
    Title.Set(Model.title, true);
    bFull = Model.full;
    Team = InContext.Style->TeamColour(RelationTeam(Model.relation, Frame.self.team));
    Elapsed = static_cast<float>(Frame.now - Model.since);
    // A figure without an entry in the table shows nothing; after the end everything stays invisible.
    if (!Look || Elapsed < 0.f || Elapsed > (bFull ? Length : BadgeLength)) Box = FSlateRect(0.f, 0.f, 0.f, 0.f);
  }

private:
  virtual void Draw(const FSurface& Surface) const override {
    if (bFull) {
      DrawDim(Surface);
      Surface.Lift();
      DrawBand(Surface);
    } else {
      DrawBadge(Surface);
    }
  }

  void DrawDim(const FSurface& Surface) const {
    static const FKey Keys[] = {{0.f, 0.f}, {0.18f, 1.f}, {0.66f, 1.f}, {1.f, 0.f}};
    const float Opacity = Keyed(Keys, Elapsed / Length, &EaseInOut);
    if (Opacity <= 0.f) return;
    const float W = Box.Right - Box.Left, H = Box.Bottom - Box.Top;
    const FVector2D Centre(W * DimCentreX, H * DimCentreY), Radii(W * DimRadiusX, H * DimRadiusY);
    const FLinearColor Clear = DimInk.CopyWithNewOpacity(0.f), Deep = DimInk.CopyWithNewOpacity(DimDepth * Opacity);
    // Three rings around the clear middle: where the dim starts, where it is full, and far outside the corners.
    constexpr int32 Steps = 48;
    constexpr float Far = 3.f;
    FMesh Mesh(Surface);
    SlateIndex Previous[3] = {};
    for (int32 Step = 0; Step <= Steps; ++Step) {
      const float Angle = UE_TWO_PI * Step / Steps;
      const FVector2D Direction(FMath::Cos(Angle) * Radii.X, FMath::Sin(Angle) * Radii.Y);
      const SlateIndex Ring[3] = {Mesh.Corner(Centre + Direction * DimClearTo, Clear), Mesh.Corner(Centre + Direction, Deep), Mesh.Corner(Centre + Direction * Far, Deep)};
      if (Step > 0) {
        for (int32 Band = 0; Band < 2; ++Band) {
          Mesh.Triangle(Previous[Band], Previous[Band + 1], Ring[Band + 1]);
          Mesh.Triangle(Previous[Band], Ring[Band + 1], Ring[Band]);
        }
      }
      FMemory::Memcpy(Previous, Ring, sizeof(Ring));
    }
    Mesh.Draw();
  }

  void DrawBand(const FSurface& Screen) const {
    const float T = Elapsed / Length;
    static const FKey Fade[] = {{0.f, 0.f}, {0.08f, 1.f}, {0.20f, 1.f}, {0.74f, 1.f}, {1.f, 0.f}};
    const float Opacity = Keyed(Fade, T, &BandEase);
    if (Opacity <= 0.f) return;
    const FCyberlaneUiStyle& Style = Screen.Style();
    const float H = Box.Bottom - Box.Top;
    const float Width = FMath::Max(BandLeastWidth, FMath::Min(BandWidth, Screen.Scale().Vw(BandWidthVw)));
    const FKey Slide[] = {{0.f, -1.1f * Width}, {0.20f, 0.f}, {0.74f, 14.f}, {1.f, 120.f}};
    const float X = Keyed(Slide, T, &BandEase);
    const FSlateRect Band(X, H * BandTopShare, X + Width, H * BandTopShare + BandHeight);
    const FSurface Surface{Screen.Out, Screen.Layer, Screen.Geometry, Screen.Context, Screen.Opacity * Opacity};
    const FSlateResourceHandle Plain = FSlateApplication::Get().GetRenderer()->GetResourceHandle(CyberlaneUiBrushes::White());
    const FLinearColor Accent = FLinearColor(Look->Accent);
    const FLinearColor RimTop = bLux ? LuxRim : Team;
    const FLinearColor From = bLux ? LuxBodyTop : BodyTop, To = bLux ? LuxBodyBottom : BodyBottom;

    // The drop shadow, then the frame: the team's line, the body, the accent's line.
    PlateLayer(Surface, Band.OffsetBy(FVector2f(0.f, ShadowDrop)), 0.f, BandHeight, Plain, [](FVector2f) { return FCorner{BandShadow.CopyWithNewOpacity(0.35f)}; });
    Surface.Lift();
    PlateLayer(Surface, Band, 0.f, Rim, Plain, [&](FVector2f) { return FCorner{RimTop}; });
    PlateLayer(Surface, Band, Rim, BandHeight - Rim, Plain, [&](FVector2f At) {
      return FCorner{FCyberlaneUiStyle::Mix(To, (At.Y - Rim) / (BandHeight - Rim * 2.f), From)};
    });
    PlateLayer(Surface, Band, BandHeight - Rim, BandHeight, Plain, [&](FVector2f) { return FCorner{Accent}; });
    Surface.Lift();

    // The image: covering the band between the two lines, placed by the figure's focus, drifting.
    if (Art.IsValid()) {
      const FVector2f Area(Width, BandHeight - Rim * 2.f), Picture(Art->GetSizeX(), Art->GetSizeY());
      const float Cover = FMath::Max(Area.X / Picture.X, Area.Y / Picture.Y);
      const FVector2f Drawn = Picture * Cover;
      const FVector2f Origin = -(Drawn - Area) * Look->Focus;
      const float Grow = FMath::Lerp(DriftScaleFrom, DriftScaleTo, T), Shift = FMath::Lerp(DriftFrom, DriftTo, T) * Drawn.X * Grow;
      const FVector2f Middle = Origin + Drawn * 0.5f;
      const FSlateResourceHandle Handle = FSlateApplication::Get().GetRenderer()->GetResourceHandle(ArtBrush);
      PlateLayer(Surface, Band, Rim, BandHeight - Rim, Handle, [&](FVector2f At) {
        // Back from the scaled and shifted picture to the picture at rest, then to its own corner.
        const FVector2f Rest = Middle + (FVector2f(At.X - Shift, At.Y - Rim) - Middle) / Grow;
        const float Seen = bLux ? 1.f - FMath::Clamp((At.X / Width - LuxFadeFrom) / (LuxFadeTo - LuxFadeFrom), 0.f, 1.f) : 1.f;
        return FCorner{FLinearColor(1.f, 1.f, 1.f, Seen), (Rest - Origin) / Drawn};
      });
      Surface.Lift();
    }

    // The sheen: a band of light along 112 degrees that crosses once.
    {
      const float Run = FMath::Clamp((Elapsed - SheenStart) / SheenLength, 0.f, 1.f);
      const float Offset = FMath::Lerp(SheenRest, SheenEnd, Elapsed < SheenStart ? 0.f : EaseOut(Run)) * Width;
      const float Angle = FMath::DegreesToRadians(SheenAngle);
      const FVector2f Along(FMath::Sin(Angle), -FMath::Cos(Angle));
      const FVector2f Area(Width, BandHeight - Rim * 2.f);
      const float Line = FMath::Abs(Area.X * Along.X) + FMath::Abs(Area.Y * Along.Y);
      PlateLayer(Surface, Band, Rim, BandHeight - Rim, Plain, [&](FVector2f At) {
        const FVector2f FromCentre = FVector2f(At.X - Offset, At.Y - Rim) - Area * 0.5f;
        const float Stop = 0.5f + FVector2f::DotProduct(FromCentre, Along) / Line;
        const float Light = Stop < SheenPeak ? (Stop - SheenFrom) / (SheenPeak - SheenFrom) : (SheenTo - Stop) / (SheenTo - SheenPeak);
        return FCorner{SheenLight.CopyWithNewOpacity(SheenLight.A * FMath::Clamp(Light, 0.f, 1.f))};
      });
      Surface.Lift();
    }

    // The meta strip: glyph, tag and title on a shade that fades to the right.
    const float MetaWidth = Width * (1.f - MetaRight);
    const float MetaHeight = MetaPadTop + MetaPadBottom + FMath::Max(GlyphSide, TagSize + TitleBelowTag + TitleSize);
    const FSlateRect Meta(Band.Left, Band.Bottom - Rim - MetaHeight, Band.Left + MetaWidth, Band.Bottom - Rim);
    {
      FMesh Mesh(Surface);
      const float Mid = Meta.Left + MetaWidth * MetaMidAt;
      Mesh.BlendQuad(FSlateRect(Meta.Left, Meta.Top, Mid, Meta.Bottom), MetaInk.CopyWithNewOpacity(MetaSolid), MetaInk.CopyWithNewOpacity(MetaMid), false);
      Mesh.BlendQuad(FSlateRect(Mid, Meta.Top, Meta.Right, Meta.Bottom), MetaInk.CopyWithNewOpacity(MetaMid), MetaInk.CopyWithNewOpacity(0.f), false);
      Mesh.Draw();
    }
    Surface.Lift();
    const float Middle = Meta.Top + MetaPadTop + (MetaHeight - MetaPadTop - MetaPadBottom) * 0.5f;
    const FSlateRect Glyph(Meta.Left + MetaPadLeft, Middle - GlyphSide * 0.5f, Meta.Left + MetaPadLeft + GlyphSide, Middle + GlyphSide * 0.5f);
    DrawGlyph(Surface, Glyph, Accent);
    const float TextLeft = Glyph.Right + MetaGap;
    const float TextTop = Middle - (TagSize + TitleBelowTag + TitleSize) * 0.5f;
    Text(Surface, FVector2D(TextLeft, TextTop + TagSize * 0.5f), *Tag, FInk(Style.Text(TagSize, 800, TagTracking), Accent), EAlign::Start, EAlign::Centre);
    FInk TitleInk(Style.Text(TitleSize, 900, TitleTracking), FLinearColor::White);
    TitleInk.Drop = FVector2D(0.0, 2.0);
    TitleInk.DropColour = TitleShadow;
    TitleInk.Edge = 2.f;
    TitleInk.EdgeColour = (bLux ? LuxGlow : Team).CopyWithNewOpacity(0.35f);
    TextIn(Surface, FSlateRect(TextLeft, TextTop + TagSize + TitleBelowTag, Meta.Right - MetaPadRight, TextTop + TagSize + TitleBelowTag + TitleSize), *Title, TitleInk);
    Surface.Lift();
    Surface.Lift();

    // LUX's flash over everything.
    if (bLux && Elapsed >= LuxFlashStart && Elapsed < LuxFlashStart + LuxFlashLength) {
      const float Gone = EaseOut((Elapsed - LuxFlashStart) / LuxFlashLength);
      PlateLayer(Surface, Band, 0.f, BandHeight, Plain, [&](FVector2f) { return FCorner{LuxFlash.CopyWithNewOpacity(LuxFlashOpacity * (1.f - Gone))}; });
    }
    Screen.Layer = Surface.Layer;
  }

  /** The figure's glyph in its 34 px box (view box 0 0 32 32 unless the sheet says otherwise). */
  void DrawGlyph(const FSurface& Surface, const FSlateRect& Glyph, const FLinearColor& Accent) const {
    const float Unit = (Glyph.Right - Glyph.Left) / 32.f;
    const FVector2D Origin(Glyph.Left, Glyph.Top);
    auto At = [&](double X, double Y) { return Origin + FVector2D(X, Y) * Unit; };
    FMesh Mesh(Surface);
    switch (Look->Glyph) {
      case EGlyph::Spinner: {
        // Eight spokes from radius 13 to 7.5, width 3.2, round caps; one turn clockwise per 650 ms.
        static const FColor Colours[8] = {FColor(0xff, 0xff, 0xff), FColor(0xff, 0xb4, 0x82), FColor(0xff, 0x7f, 0xb5), FColor(0xff, 0x4f, 0x9a),
                                          FColor(0xff, 0x4f, 0x9a), FColor(0xff, 0xb4, 0x82), FColor(0xff, 0xff, 0xff), FColor(0xff, 0xb4, 0x82)};
        static const float Opacities[8] = {1.f, 1.f, 1.f, 1.f, 0.72f, 0.56f, 0.45f, 0.82f};
        const float Turn = Elapsed / SpinSeconds;
        for (int32 Spoke = 0; Spoke < 8; ++Spoke) {
          const float Angle = (Spoke / 8.f + Turn) * UE_TWO_PI;
          const FVector2D Direction(FMath::Sin(Angle), -FMath::Cos(Angle));
          const FLinearColor Colour = FLinearColor(Colours[Spoke]).CopyWithNewOpacity(Opacities[Spoke]);
          const FVector2D Outer = At(16, 16) + Direction * 13.0 * Unit, Inner = At(16, 16) + Direction * 7.5 * Unit;
          Mesh.Stroke(Outer, Inner, 3.2f * Unit, Colour);
          Mesh.Disc(Outer, 1.6f * Unit, Colour);
          Mesh.Disc(Inner, 1.6f * Unit, Colour);
        }
        break;
      }
      case EGlyph::Flames: {
        // Five candles: a flame (M3 1 C4.6 3.6 5.6 5 5.6 6.8 A2.6 2.6 0 0 1 0.4 6.8 C0.4 5 1.4 3.6 3 1 Z) over a candle.
        const FLinearColor Flame = FLinearColor(FColor(0xff, 0xb8, 0x5c)), Candle = FLinearColor(FColor(0xed, 0xe6, 0xd8));
        for (int32 Index = 0; Index < 5; ++Index) {
          const double X = 1.0 + 6.2 * Index, Y = 9.0;
          TArray<FVector2D, TInlineAllocator<24>> Outline;
          Outline.Add(At(X + 3, Y + 1));
          TArray<FVector2D> Points;
          Curve(Points, At(X + 3, Y + 1), At(X + 4.6, Y + 3.6), At(X + 5.6, Y + 5), At(X + 5.6, Y + 6.8));
          // The arc under the flame: the lower half of a circle of radius 2.6 about (3, 6.8).
          for (int32 Step = 1; Step < 6; ++Step) {
            const double Angle = UE_PI * Step / 6.0;
            Points.Add(At(X + 3 + 2.6 * FMath::Cos(Angle), Y + 6.8 + 2.6 * FMath::Sin(Angle)));
          }
          Points.Add(At(X + 0.4, Y + 6.8));
          Curve(Points, At(X + 0.4, Y + 6.8), At(X + 0.4, Y + 5), At(X + 1.4, Y + 3.6), At(X + 3, Y + 1));
          Outline.Append(Points);
          // Drawn as a fan from the flame's middle, which sees its whole outline.
          const SlateIndex Hub = Mesh.Corner(At(X + 3, Y + 6), Flame);
          SlateIndex Previous = Mesh.Corner(Outline[0], Flame);
          for (int32 Point = 1; Point < Outline.Num(); ++Point) {
            const SlateIndex Next = Mesh.Corner(Outline[Point], Flame);
            Mesh.Triangle(Hub, Previous, Next);
            Previous = Next;
          }
          const FVector2D TopLeft = At(X + 1.6, Y + 10.4), BottomRight = At(X + 4.4, Y + 14.8);
          Mesh.Quad(FSlateRect(TopLeft.X, TopLeft.Y, BottomRight.X, BottomRight.Y), Candle, false);
        }
        break;
      }
      case EGlyph::LuxEye: {
        const FLinearColor Light = LuxRim, Gold = FLinearColor(FColor(0xf2, 0xd3, 0x9b));
        Mesh.Disc(At(14, 18), 10.1f * Unit, Light, 7.9f * Unit);
        Mesh.Disc(At(14, 18), 5.9f * Unit, Gold, 4.9f * Unit);
        Mesh.Disc(At(14, 18), 1.8f * Unit, Light);
        // M20.4 11.6 C24 9.6 27 6.6 29.4 2.6 C28.4 7.6 25.6 11.4 21.8 13.2 Z
        TArray<FVector2D> Lash = {At(20.4, 11.6)};
        Curve(Lash, At(20.4, 11.6), At(24, 9.6), At(27, 6.6), At(29.4, 2.6));
        Curve(Lash, At(29.4, 2.6), At(28.4, 7.6), At(25.6, 11.4), At(21.8, 13.2));
        const SlateIndex Hub = Mesh.Corner(At(24.5, 9.2), Light);
        SlateIndex Previous = Mesh.Corner(Lash.Last(), Light);
        for (const FVector2D& Point : Lash) {
          const SlateIndex Next = Mesh.Corner(Point, Light);
          Mesh.Triangle(Hub, Previous, Next);
          Previous = Next;
        }
        break;
      }
      case EGlyph::Oval: {
        // 24 x 34 px: an ellipse with a 2 px border in the accent, a 160 degree white wash and a highlight.
        const FVector2D Centre = (Glyph.GetTopLeft() + Glyph.GetBottomRight()) * 0.5;
        const FVector2D Radii(12.0, 17.0);
        constexpr int32 Steps = 40;
        const FVector2D WashAlong(FMath::Sin(FMath::DegreesToRadians(160.f)), -FMath::Cos(FMath::DegreesToRadians(160.f)));
        const FVector2D Shine = Centre + FVector2D((0.36 - 0.5) * 24.0, (0.30 - 0.5) * 34.0);
        const SlateIndex Hub = Mesh.Corner(Shine, FLinearColor::White);
        SlateIndex PreviousRim = 0, PreviousInner = 0, PreviousShine = 0;
        for (int32 Step = 0; Step <= Steps; ++Step) {
          const double Angle = UE_TWO_PI * Step / Steps;
          const FVector2D Direction(FMath::Cos(Angle), FMath::Sin(Angle));
          const FVector2D Edge = Centre + Direction * Radii, Inside = Centre + Direction * (Radii - FVector2D(2.0, 2.0));
          const float Stop = FMath::Clamp(0.5f + static_cast<float>(FVector2D::DotProduct(Inside - Centre, WashAlong) / 34.0), 0.f, 1.f);
          const SlateIndex RimCorner = Mesh.Corner(Edge, Accent);
          const SlateIndex InnerCorner = Mesh.Corner(Inside, FLinearColor(1.f, 1.f, 1.f, FMath::Lerp(0.5f, 0.08f, Stop)));
          const SlateIndex ShineCorner = Mesh.Corner(Shine + Direction * FVector2D(0.30 * 24.0, 0.22 * 34.0), FLinearColor(1.f, 1.f, 1.f, 0.f));
          if (Step > 0) {
            Mesh.Triangle(PreviousRim, RimCorner, InnerCorner);
            Mesh.Triangle(PreviousRim, InnerCorner, PreviousInner);
            Mesh.Triangle(Hub, PreviousShine, ShineCorner);
          }
          PreviousRim = RimCorner;
          PreviousInner = InnerCorner;
          PreviousShine = ShineCorner;
        }
        // The wash inside the border, as a fan about the centre.
        const SlateIndex Middle = Mesh.Corner(Centre, FLinearColor(1.f, 1.f, 1.f, FMath::Lerp(0.5f, 0.08f, 0.5f)));
        SlateIndex Previous = 0;
        for (int32 Step = 0; Step <= Steps; ++Step) {
          const double Angle = UE_TWO_PI * Step / Steps;
          const FVector2D Inside = Centre + FVector2D(FMath::Cos(Angle), FMath::Sin(Angle)) * (Radii - FVector2D(2.0, 2.0));
          const float Stop = FMath::Clamp(0.5f + static_cast<float>(FVector2D::DotProduct(Inside - Centre, WashAlong) / 34.0), 0.f, 1.f);
          const SlateIndex Next = Mesh.Corner(Inside, FLinearColor(1.f, 1.f, 1.f, FMath::Lerp(0.5f, 0.08f, Stop)));
          if (Step > 0) Mesh.Triangle(Middle, Previous, Next);
          Previous = Next;
        }
        break;
      }
      case EGlyph::Higgsfield: {
        // The public build draws the lime tile alone. Standalone logo files stay out of this repository.
        const FLinearColor Lime = FLinearColor(FColor(0xD1, 0xFE, 0x17));
        const float Radius = 7.f * Unit;
        Mesh.Quad(FSlateRect(Glyph.Left + Radius, Glyph.Top, Glyph.Right - Radius, Glyph.Bottom), Lime, false);
        Mesh.Quad(FSlateRect(Glyph.Left, Glyph.Top + Radius, Glyph.Right, Glyph.Bottom - Radius), Lime, false);
        const FVector2D Corners[] = {{Glyph.Left + Radius, Glyph.Top + Radius}, {Glyph.Right - Radius, Glyph.Top + Radius},
                                     {Glyph.Right - Radius, Glyph.Bottom - Radius}, {Glyph.Left + Radius, Glyph.Bottom - Radius}};
        for (const FVector2D& Corner : Corners) Mesh.Disc(Corner, Radius, Lime);
        break;
      }
    }
    Mesh.Draw();
  }

  void DrawBadge(const FSurface& Screen) const {
    static const FKey Keys[] = {{0.f, 0.f}, {0.20f, 1.f}, {0.80f, 1.f}, {1.f, 0.f}};
    const float Opacity = Keyed(Keys, Elapsed / BadgeLength, &EaseOut);
    if (Opacity <= 0.f) return;
    const FCyberlaneUiStyle& Style = Screen.Style();
    const FSurface Surface{Screen.Out, Screen.Layer, Screen.Geometry, Screen.Context, Screen.Opacity * Opacity};
    const FLinearColor Accent = FLinearColor(Look->Accent);
    const FInk TagInk(Style.Text(TagSize, 800, TagTracking), Accent);
    FInk TitleInk(Style.Text(BadgeTitle, 900, TitleTracking), FLinearColor::White);
    TitleInk.Drop = FVector2D(0.0, 2.0);
    TitleInk.DropColour = TitleShadow;
    const float TagWidth = Measure(TagInk.Font, ShortTag, Surface.PixelScale()).X, TitleWidth = Measure(TitleInk.Font, *Title, Surface.PixelScale()).X;
    const float Height = BadgePadY * 2.f + BadgeTitle;
    const FSlateRect Badge(BadgeLeft, BadgeTop, BadgeLeft + BadgeTeamEdge + BadgePadX * 2.f + TagWidth + BadgeGap + TitleWidth + BadgeAccentEdge, BadgeTop + Height);
    Fill(Surface, Badge, BadgeFill);
    Surface.Lift();
    Fill(Surface, FSlateRect(Badge.Left, Badge.Top, Badge.Left + BadgeTeamEdge, Badge.Bottom), Team);
    Fill(Surface, FSlateRect(Badge.Right - BadgeAccentEdge, Badge.Top, Badge.Right, Badge.Bottom), Accent);
    const float Middle = (Badge.Top + Badge.Bottom) * 0.5f, Left = Badge.Left + BadgeTeamEdge + BadgePadX;
    Text(Surface, FVector2D(Left, Middle), ShortTag, TagInk, EAlign::Start, EAlign::Centre);
    Text(Surface, FVector2D(Left + TagWidth + BadgeGap, Middle), *Title, TitleInk, EAlign::Start, EAlign::Centre);
    Screen.Layer = Surface.Layer + 1;
  }

  FCyberlaneHudText Figure, Tag, Title;
  FString ShortTag;
  const FLook* Look = nullptr;
  TStrongObjectPtr<UTexture2D> Art;
  FSlateBrush ArtBrush;
  FLinearColor Team = FLinearColor::White;
  float Elapsed = 0.f;
  bool bFull = true;
  bool bLux = false;
};

bool Shown(const cl::view::Frame& Frame) {
  return Frame.screen == cl::view::Screen::Match && Frame.hud.cutIn.shown;
}

}  // namespace CutIn

CYBERLANE_REGISTER(Screen, CutIn) {
  Registry.Add(TEXT("CutIn"), CyberlaneHud::Entry<CutIn::SElement>(38, &CutIn::Shown));
}
