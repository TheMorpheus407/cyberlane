// The HUD's painting: see HudPaint.h. Design: docs/unreal/modules/ui/hud.md (conventions), ui/tokens.md 2, 3, 6.
#include "HudPaint.h"

#include "Brushes/SlateRoundedBoxBrush.h"
#include "Common/UiBrushes.h"
#include "Fonts/FontCache.h"
#include "Framework/Application/SlateApplication.h"
#include "Rendering/SlateRenderer.h"

namespace CyberlaneHudPaint {
namespace HudPaint {

FLinearColor Faded(const FLinearColor& Colour, float Opacity) {
  return FLinearColor(Colour.R, Colour.G, Colour.B, Colour.A * Opacity);
}

FPaintGeometry Place(const FSurface& Canvas, const FSlateRect& Box) {
  return Canvas.Geometry.ToPaintGeometry(FVector2f(Box.Right - Box.Left, Box.Bottom - Box.Top), FSlateLayoutTransform(FVector2f(Box.Left, Box.Top)));
}

FGeometry Child(const FSurface& Canvas, const FSlateRect& Box) {
  return Canvas.Geometry.MakeChild(FVector2f(Box.Right - Box.Left, Box.Bottom - Box.Top), FSlateLayoutTransform(FVector2f(Box.Left, Box.Top)));
}

// ---- Shaped lines of text, kept while they are drawn ---------------------------------------------------------------
// A line is shaped once per (text, font, scale) and kept as long as some element draws or measures it: the HUD's
// texts change a few times a second at most, and shaping is the costly part of a line.

struct FShapedLine {
  FString Text;
  FSlateFontInfo Font;
  float Scale = 1.f;
  FShapedGlyphSequencePtr Glyphs;
  uint64 UsedAt = 0;
};

struct FElided {
  FString Text;
  FSlateFontInfo Font;
  float MaxWidth = 0.f;
  float Scale = 1.f;
  FString Result;
  uint64 UsedAt = 0;
};

/** Frames a line or a cut text is kept after its last use, and how often the unused ones are looked for. */
constexpr uint64 KeptFrames = 600;
constexpr uint64 SweepEvery = 120;

struct FTextMemory {
  TMap<uint32, FShapedLine> Lines;
  TMap<uint32, FElided> Cuts;
  uint64 SweptAt = 0;
  FDelegateHandle FlushHandle;

  void Sweep() {
    if (GFrameCounter < SweptAt + SweepEvery) return;
    SweptAt = GFrameCounter;
    for (auto It = Lines.CreateIterator(); It; ++It)
      if (It.Value().UsedAt + KeptFrames < GFrameCounter) It.RemoveCurrent();
    for (auto It = Cuts.CreateIterator(); It; ++It)
      if (It.Value().UsedAt + KeptFrames < GFrameCounter) It.RemoveCurrent();
  }
};

FTextMemory& TextMemory() {
  static FTextMemory Memory;
  return Memory;
}

float SnappedScale(float PixelScale) {
  // One shaping per scale that differs visibly: a sixteenth of a pixel per unit.
  return FMath::Max(0.0625f, FMath::RoundToFloat(PixelScale * 16.f) / 16.f);
}

const FShapedLine* Shaped(const FSlateFontInfo& Font, FStringView Text, float PixelScale) {
  if (Text.IsEmpty() || !FSlateApplication::IsInitialized()) return nullptr;
  FSlateRenderer* Renderer = FSlateApplication::Get().GetRenderer();
  if (!Renderer) return nullptr;
  FTextMemory& Memory = TextMemory();
  if (!Memory.FlushHandle.IsValid()) {
    // The font cache drops its atlases (a device change, a level change): the kept lines go with them.
    Memory.FlushHandle = Renderer->GetFontCache()->OnReleaseResources().AddLambda([](const FSlateFontCache&) { TextMemory().Lines.Reset(); });
  }
  Memory.Sweep();
  const float Scale = SnappedScale(PixelScale);
  const uint32 Key = HashCombine(HashCombine(GetTypeHash(Text), GetTypeHash(Font)), GetTypeHash(Scale));
  FShapedLine& Line = Memory.Lines.FindOrAdd(Key);
  if (!Line.Glyphs || Line.Scale != Scale || !Text.Equals(Line.Text, ESearchCase::CaseSensitive) || !(Line.Font == Font)) {
    Line.Text = FString(Text);
    Line.Font = Font;
    Line.Scale = Scale;
    Line.Glyphs = Renderer->GetFontCache()->ShapeBidirectionalText(Line.Text, Font, Scale, TextBiDi::ETextDirection::LeftToRight, ETextShapingMethod::Auto);
  }
  Line.UsedAt = GFrameCounter;
  return &Line;
}

FVector2D SizeOf(const FShapedLine& Line) {
  return FVector2D(Line.Glyphs->GetMeasuredWidth(), Line.Glyphs->GetMaxTextHeight()) / Line.Scale;
}

FSlateFontInfo WithEdge(const FInk& Ink) {
  FSlateFontInfo Font = Ink.Font;
  if (Ink.Edge > 0.f) Font.OutlineSettings = FFontOutlineSettings(FMath::Max(1, FMath::RoundToInt32(Ink.Edge)), Ink.EdgeColour);
  return Font;
}

float Aligned(float Anchor, float Length, EAlign Align) {
  return Align == EAlign::Start ? Anchor : Align == EAlign::Centre ? Anchor - Length * 0.5f : Anchor - Length;
}

}  // namespace HudPaint

float FSurface::Hair(float Units) const {
  const float Pixels = PixelScale();
  return Pixels > 0.f ? FMath::Max(1.f, FMath::RoundToFloat(Units * Pixels)) / Pixels : Units;
}

void Fill(const FSurface& Canvas, const FSlateRect& Box, const FLinearColor& Colour) {
  if (Box.Right <= Box.Left || Box.Bottom <= Box.Top || Colour.A <= 0.f) return;
  FSlateDrawElement::MakeBox(Canvas.Out, Canvas.Layer, HudPaint::Place(Canvas, Box), &CyberlaneUiBrushes::White(), ESlateDrawEffect::None,
                             HudPaint::Faded(Colour, Canvas.Opacity));
}

void Border(const FSurface& Canvas, const FSlateRect& Box, const FSides& Colours, float Width) {
  const float W = FMath::Min(Canvas.Hair(Width), FMath::Min(Box.Right - Box.Left, Box.Bottom - Box.Top) * 0.5f);
  if (W <= 0.f) return;
  Fill(Canvas, FSlateRect(Box.Left, Box.Top, Box.Right, Box.Top + W), Colours.Top);
  Fill(Canvas, FSlateRect(Box.Left, Box.Bottom - W, Box.Right, Box.Bottom), Colours.Bottom);
  Fill(Canvas, FSlateRect(Box.Left, Box.Top + W, Box.Left + W, Box.Bottom - W), Colours.Left);
  Fill(Canvas, FSlateRect(Box.Right - W, Box.Top + W, Box.Right, Box.Bottom - W), Colours.Right);
}

void DashedBorder(const FSurface& Canvas, const FSlateRect& Box, const FLinearColor& Colour, float Dash) {
  const float Half = Canvas.Hair() * 0.5f;
  TArray<FVector2f> Points = {FVector2f(Box.Left + Half, Box.Top + Half), FVector2f(Box.Right - Half, Box.Top + Half), FVector2f(Box.Right - Half, Box.Bottom - Half),
                              FVector2f(Box.Left + Half, Box.Bottom - Half), FVector2f(Box.Left + Half, Box.Top + Half)};
  FSlateDrawElement::MakeDashedLines(Canvas.Out, Canvas.Layer, Canvas.Geometry.ToPaintGeometry(), MoveTemp(Points), ESlateDrawEffect::None,
                                     HudPaint::Faded(Colour, Canvas.Opacity), Canvas.Hair() * Canvas.PixelScale(), Dash * Canvas.PixelScale());
}

void Blend(const FSurface& Canvas, const FSlateRect& Box, const FLinearColor& From, const FLinearColor& To, bool bVertical) {
  FMesh Mesh(Canvas);
  Mesh.BlendQuad(Box, From, To, bVertical);
  Mesh.Draw();
}

void Gradient(const FSurface& Canvas, const FSlateRect& Box, const FCyberlaneUiGradient& Ramp) {
  const FGeometry Child = HudPaint::Child(Canvas, Box);
  CyberlaneUiBrushes::Gradient({Canvas.Out, Canvas.Layer, Child, Canvas.Opacity}, Ramp);
}

void Frame(const FSurface& Canvas, const FSlateRect& Box, float BezelWidth) {
  const FGeometry Child = HudPaint::Child(Canvas, Box);
  Canvas.Layer = CyberlaneUiBrushes::HudFrame({Canvas.Out, Canvas.Layer, Child, Canvas.Opacity}, BezelWidth) + 1;
}

void Rounded(const FSurface& Canvas, const FSlateRect& Box, float Radius, const FLinearColor& Fill, const FLinearColor& Line) {
  if (Box.Right <= Box.Left || Box.Bottom <= Box.Top) return;
  // The engine fills a rounded box with the element's tint and draws its outline in the brush's own colour, so the
  // brush is made per call (a value: the element copies radius and outline, and the brush has no resource).
  const FSlateRoundedBoxBrush Brush(FLinearColor::White, Radius, HudPaint::Faded(Line, Canvas.Opacity), Canvas.Hair());
  FSlateDrawElement::MakeBox(Canvas.Out, Canvas.Layer, HudPaint::Place(Canvas, Box), &Brush, ESlateDrawEffect::None, HudPaint::Faded(Fill, Canvas.Opacity));
}

void Image(const FSurface& Canvas, const FSlateRect& Box, const FSlateBrush& Brush, const FLinearColor& Tint) {
  if (Box.Right <= Box.Left || Box.Bottom <= Box.Top) return;
  FSlateDrawElement::MakeBox(Canvas.Out, Canvas.Layer, HudPaint::Place(Canvas, Box), &Brush, ESlateDrawEffect::None, HudPaint::Faded(Tint, Canvas.Opacity));
}

void Icon(const FSurface& Canvas, const FSlateRect& Box, const CyberlaneIcon::FGlyph& Glyph, const FLinearColor& Colour, float Spin) {
  const FGeometry Child = HudPaint::Child(Canvas, Box);
  CyberlaneIcon::Paint({Canvas.Out, Canvas.Layer, Child, Canvas.Opacity}, Glyph, Colour, Spin);
}

void Portrait(const FSurface& Canvas, const FSlateRect& Box, const CyberlanePortrait::FArt& Art, bool bFace, ECyberlanePortraitLook Look) {
  const FGeometry Child = HudPaint::Child(Canvas, Box);
  CyberlanePortrait::Paint({Canvas.Out, Canvas.Layer, Child, Canvas.Opacity}, Art, bFace, Look);
}

void Tile(const FSurface& Canvas, const FSlateRect& Box, const CyberlaneProgramIcon::FTile& Tile) {
  const FGeometry Child = HudPaint::Child(Canvas, Box);
  CyberlaneProgramIcon::Paint({Canvas.Out, Canvas.Layer, Child, Canvas.Opacity}, Tile);
}

void CreditMark(const FSurface& Canvas, const FSlateRect& Box) {
  const FGeometry Child = HudPaint::Child(Canvas, Box);
  CyberlaneUiBrushes::CreditMark({Canvas.Out, Canvas.Layer, Child, Canvas.Opacity});
}

FMesh::FMesh(const FSurface& InCanvas) : Canvas(InCanvas) {}

SlateIndex FMesh::Corner(FVector2D At, const FLinearColor& Colour) {
  return static_cast<SlateIndex>(Vertices.Add(FSlateVertex::Make<ESlateVertexRounding::Disabled>(
      Canvas.Geometry.GetAccumulatedRenderTransform(), FVector2f(At), FVector2f::ZeroVector, HudPaint::Faded(Colour, Canvas.Opacity).ToFColorSRGB())));
}

void FMesh::Triangle(SlateIndex A, SlateIndex B, SlateIndex C) {
  Indices.Append({A, B, C});
}

void FMesh::Quad(const FSlateRect& Box, const FLinearColor& Colour, bool bSnap) {
  if (Box.Right <= Box.Left || Box.Bottom <= Box.Top || Colour.A <= 0.f) return;
  const FColor Tint = HudPaint::Faded(Colour, Canvas.Opacity).ToFColorSRGB();
  const FSlateRenderTransform& Transform = Canvas.Geometry.GetAccumulatedRenderTransform();
  const FVector2f Corners[] = {FVector2f(Box.Left, Box.Top), FVector2f(Box.Right, Box.Top), FVector2f(Box.Right, Box.Bottom), FVector2f(Box.Left, Box.Bottom)};
  const SlateIndex First = static_cast<SlateIndex>(Vertices.Num());
  for (const FVector2f& Corner : Corners) {
    Vertices.Add(bSnap ? FSlateVertex::Make<ESlateVertexRounding::Enabled>(Transform, Corner, FVector2f::ZeroVector, Tint)
                       : FSlateVertex::Make<ESlateVertexRounding::Disabled>(Transform, Corner, FVector2f::ZeroVector, Tint));
  }
  Indices.Append({First, static_cast<SlateIndex>(First + 1), static_cast<SlateIndex>(First + 2), First, static_cast<SlateIndex>(First + 2),
                  static_cast<SlateIndex>(First + 3)});
}

void FMesh::BlendQuad(const FSlateRect& Box, const FLinearColor& From, const FLinearColor& To, bool bVertical) {
  if (Box.Right <= Box.Left || Box.Bottom <= Box.Top) return;
  const SlateIndex A = Corner(FVector2D(Box.Left, Box.Top), From);
  const SlateIndex B = Corner(FVector2D(Box.Right, Box.Top), bVertical ? From : To);
  const SlateIndex C = Corner(FVector2D(Box.Right, Box.Bottom), To);
  const SlateIndex D = Corner(FVector2D(Box.Left, Box.Bottom), bVertical ? To : From);
  Triangle(A, B, C);
  Triangle(A, C, D);
}

void FMesh::Convex(TConstArrayView<FVector2D> Points, const FLinearColor& Colour) {
  if (Points.Num() < 3) return;
  const SlateIndex First = Corner(Points[0], Colour);
  SlateIndex Previous = Corner(Points[1], Colour);
  for (int32 Index = 2; Index < Points.Num(); ++Index) {
    const SlateIndex Next = Corner(Points[Index], Colour);
    Triangle(First, Previous, Next);
    Previous = Next;
  }
}

void FMesh::Disc(FVector2D Centre, float Radius, const FLinearColor& Colour, float Inner, float StartTurns, float SweepTurns) {
  if (Radius <= 0.f || SweepTurns <= 0.f) return;
  // A step of about two device pixels along the rim, within sane bounds.
  const int32 Steps = FMath::Clamp(FMath::CeilToInt32(UE_TWO_PI * Radius * Canvas.PixelScale() * FMath::Min(SweepTurns, 1.f) / 2.f), 6, 96);
  const SlateIndex Hub = Inner > 0.f ? 0 : Corner(Centre, Colour);
  SlateIndex PreviousOuter = 0, PreviousInner = 0;
  for (int32 Step = 0; Step <= Steps; ++Step) {
    const float Angle = (StartTurns + FMath::Min(SweepTurns, 1.f) * Step / Steps) * UE_TWO_PI;
    const FVector2D Direction(FMath::Sin(Angle), -FMath::Cos(Angle));
    const SlateIndex Outer = Corner(Centre + Direction * Radius, Colour);
    const SlateIndex InnerCorner = Inner > 0.f ? Corner(Centre + Direction * Inner, Colour) : Hub;
    if (Step > 0) {
      Triangle(PreviousOuter, Outer, InnerCorner);
      if (Inner > 0.f) Triangle(PreviousOuter, InnerCorner, PreviousInner);
    }
    PreviousOuter = Outer;
    PreviousInner = InnerCorner;
  }
}

void FMesh::Stroke(FVector2D From, FVector2D To, float Width, const FLinearColor& Colour) {
  const FVector2D Along = (To - From).GetSafeNormal();
  if (Along.IsZero()) return;
  const FVector2D Side = FVector2D(-Along.Y, Along.X) * Width * 0.5;
  const FVector2D Points[] = {From + Side, To + Side, To - Side, From - Side};
  Convex(Points, Colour);
}

void FMesh::Draw() {
  if (!Indices.IsEmpty() && FSlateApplication::IsInitialized()) {
    const FSlateResourceHandle Handle = FSlateApplication::Get().GetRenderer()->GetResourceHandle(CyberlaneUiBrushes::White());
    FSlateDrawElement::MakeCustomVerts(Canvas.Out, Canvas.Layer, Handle, Vertices, Indices, nullptr, 0, 0);
  }
  Vertices.Reset();
  Indices.Reset();
}

void Line(const FSurface& Canvas, TConstArrayView<FVector2D> Points, const FLinearColor& Colour, float Width) {
  if (Points.Num() < 2) return;
  TArray<FVector2f> Path;
  Path.Reserve(Points.Num());
  for (const FVector2D& Point : Points) Path.Add(FVector2f(Point));
  FSlateDrawElement::MakeLines(Canvas.Out, Canvas.Layer, Canvas.Geometry.ToPaintGeometry(), MoveTemp(Path), ESlateDrawEffect::None,
                               HudPaint::Faded(Colour, Canvas.Opacity), true, Width * Canvas.PixelScale());
}

void Circle(const FSurface& Canvas, FVector2D Centre, float Radius, const FLinearColor& Colour, float Width, float Dash) {
  if (Radius <= 0.f) return;
  const int32 Steps = FMath::Clamp(FMath::CeilToInt32(UE_TWO_PI * Radius * Canvas.PixelScale() / 2.f), 12, 96);
  TArray<FVector2f> Path;
  Path.Reserve(Steps + 1);
  for (int32 Step = 0; Step <= Steps; ++Step) {
    const float Angle = UE_TWO_PI * Step / Steps;
    Path.Add(FVector2f(Centre.X + FMath::Sin(Angle) * Radius, Centre.Y - FMath::Cos(Angle) * Radius));
  }
  const FLinearColor Tint = HudPaint::Faded(Colour, Canvas.Opacity);
  if (Dash > 0.f) {
    FSlateDrawElement::MakeDashedLines(Canvas.Out, Canvas.Layer, Canvas.Geometry.ToPaintGeometry(), MoveTemp(Path), ESlateDrawEffect::None, Tint,
                                       Width * Canvas.PixelScale(), Dash * Canvas.PixelScale());
  } else {
    FSlateDrawElement::MakeLines(Canvas.Out, Canvas.Layer, Canvas.Geometry.ToPaintGeometry(), MoveTemp(Path), ESlateDrawEffect::None, Tint, true,
                                 Width * Canvas.PixelScale());
  }
}

FInk FInk::Shadowed(const FCyberlaneUiStyle& Style) const {
  // tokens.md 6: (0, 1) blur 2 and (0, 0) blur 3, both --c-void. The two soft shadows are one dark edge of a unit and
  // one copy a unit lower: the same weight around the glyphs with two text elements instead of a blur.
  FInk Ink = *this;
  Ink.Edge = 1.f;
  Ink.EdgeColour = Style.HudTextShadowFar.Colour.CopyWithNewOpacity(0.6f);
  Ink.Drop = Style.HudTextShadowNear.Offset;
  Ink.DropColour = Style.HudTextShadowNear.Colour.CopyWithNewOpacity(0.75f);
  return Ink;
}

FVector2D Measure(const FSlateFontInfo& Font, FStringView Text, float PixelScale) {
  const HudPaint::FShapedLine* Line = HudPaint::Shaped(Font, Text, PixelScale);
  return Line ? HudPaint::SizeOf(*Line) : FVector2D::ZeroVector;
}

FString Elide(const FSlateFontInfo& Font, const FString& Text, float MaxWidth, float PixelScale) {
  const double Whole = Measure(Font, Text, PixelScale).X;
  // Half a unit of slack: a width measured at one scale and drawn at another differs by rounding, not by a letter.
  if (Whole <= MaxWidth + 0.5 || Text.IsEmpty()) return Text;
  HudPaint::FTextMemory& Memory = HudPaint::TextMemory();
  const float Scale = HudPaint::SnappedScale(PixelScale);
  const uint32 Key = HashCombine(HashCombine(HashCombine(GetTypeHash(Text), GetTypeHash(Font)), GetTypeHash(Scale)), GetTypeHash(MaxWidth));
  HudPaint::FElided& Cut = Memory.Cuts.FindOrAdd(Key);
  if (Cut.Result.IsEmpty() || Cut.MaxWidth != MaxWidth || Cut.Scale != Scale || Cut.Text != Text || !(Cut.Font == Font)) {
    Cut.Text = Text;
    Cut.Font = Font;
    Cut.MaxWidth = MaxWidth;
    Cut.Scale = Scale;
    static const TCHAR Ellipsis[] = TEXT("…");
    Cut.Result = Ellipsis;
    // Start from the share of the text that fits by width and take letters away until it does.
    for (int32 Kept = FMath::Min(Text.Len() - 1, FMath::FloorToInt32(Text.Len() * MaxWidth / Whole)); Kept > 0; --Kept) {
      const FString Candidate = Text.Left(Kept).TrimEnd() + Ellipsis;
      if (Measure(Font, Candidate, PixelScale).X <= MaxWidth) {
        Cut.Result = Candidate;
        break;
      }
    }
  }
  Cut.UsedAt = GFrameCounter;
  return Cut.Result;
}

FSlateRect Text(const FSurface& Canvas, FVector2D Anchor, FStringView Text, const FInk& Ink, EAlign Horizontal, EAlign Vertical) {
  const FSlateFontInfo Font = HudPaint::WithEdge(Ink);
  const HudPaint::FShapedLine* Line = HudPaint::Shaped(Font, Text, Canvas.PixelScale());
  if (!Line) return FSlateRect(Anchor.X, Anchor.Y, Anchor.X, Anchor.Y);
  const FVector2D Size = HudPaint::SizeOf(*Line);
  const float Left = HudPaint::Aligned(Anchor.X, Size.X, Horizontal);
  const float Top = HudPaint::Aligned(Anchor.Y, Size.Y, Vertical);
  const FSlateRect Placed(Left, Top, Left + Size.X, Top + Size.Y);
  const FShapedGlyphSequenceRef Glyphs = Line->Glyphs.ToSharedRef();
  const FLinearColor Edge = HudPaint::Faded(Ink.EdgeColour, Canvas.Opacity);
  int32 Layer = Canvas.Layer;
  if (!Ink.Drop.IsZero()) {
    const FLinearColor Drop = HudPaint::Faded(Ink.DropColour, Canvas.Opacity);
    FSlateDrawElement::MakeShapedText(Canvas.Out, Layer, HudPaint::Place(Canvas, Placed.OffsetBy(FVector2f(Ink.Drop))), Glyphs, ESlateDrawEffect::None, Drop,
                                      FLinearColor(Drop.R, Drop.G, Drop.B, Drop.A * Edge.A));
    ++Layer;
  }
  FSlateDrawElement::MakeShapedText(Canvas.Out, Layer, HudPaint::Place(Canvas, Placed), Glyphs, ESlateDrawEffect::None,
                                    HudPaint::Faded(Ink.Colour, Canvas.Opacity), Edge);
  return Placed;
}

FSlateRect TextIn(const FSurface& Canvas, const FSlateRect& Box, const FString& Text, const FInk& Ink, EAlign Horizontal, bool bElide) {
  const float Width = Box.Right - Box.Left;
  const FString Shown = bElide ? Elide(HudPaint::WithEdge(Ink), Text, Width, Canvas.PixelScale()) : Text;
  const float X = Horizontal == EAlign::Start ? Box.Left : Horizontal == EAlign::Centre ? (Box.Left + Box.Right) * 0.5f : Box.Right;
  return CyberlaneHudPaint::Text(Canvas, FVector2D(X, (Box.Top + Box.Bottom) * 0.5f), Shown, Ink, Horizontal, EAlign::Centre);
}

cl::view::Team RelationTeam(cl::view::Relation Side, cl::view::Team OwnTeam) {
  using cl::view::Relation;
  using cl::view::Team;
  if (Side == Relation::Neutral || OwnTeam == Team::Neutral) return Team::Neutral;
  if (Side == Relation::Enemy) return OwnTeam == Team::A ? Team::B : Team::A;
  return OwnTeam;
}

FLinearColor RelationColour(const FCyberlaneUiContext& Context, cl::view::Relation Relation, cl::view::Team OwnTeam, const FLinearColor& NoTeam) {
  const cl::view::Team Team = RelationTeam(Relation, OwnTeam);
  return Team == cl::view::Team::Neutral ? NoTeam : Context.Style->TeamColour(Team);
}

}  // namespace CyberlaneHudPaint
