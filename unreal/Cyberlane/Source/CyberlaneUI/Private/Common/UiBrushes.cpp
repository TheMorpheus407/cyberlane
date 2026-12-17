// Panel and control painting from docs/unreal/modules/ui/tokens.md, section UiBrushes.
// Browser references: C/ui/tokens.css:63-127 and C/ui/components.css:17-29,55-62.
#include "UiBrushes.h"

#include "CyberlaneUILog.h"
#include "Brushes/SlateColorBrush.h"
#include "Fonts/FontMeasure.h"
#include "Engine/Texture2D.h"
#include "Framework/Application/SlateApplication.h"
#include "Rendering/SlateRenderer.h"
#include "UObject/StrongObjectPtr.h"
#include <cmath>

namespace CyberlaneUiBrushes {
namespace {

constexpr double Hairline = 1.;
constexpr double TerminalBottomThickness = 2.;
constexpr double PanelCut = 10.;
constexpr double BezelSlice = 45.;
constexpr double CutBand = 1.3;
constexpr double PrimaryLeg = 8.5;
constexpr double PrimaryDiagonal = 6.;
constexpr double PrimarySoftEdge = 0.5;
using FOutline = TArray<FVector2D, TInlineAllocator<16>>;

FPaint Above(const FPaint& Paint, int32 Layer) {
  return {Paint.Out, Layer + 1, Paint.Geometry, Paint.Opacity};
}

// MakeCustomVerts takes default-allocator arrays. Reuse their storage between submissions.
struct FMesh {
  TArray<FSlateVertex> Vertices;
  TArray<SlateIndex> Indices;

  SlateIndex Vertex(const FPaint& Paint, FVector2D P, FLinearColor Colour, FVector2f UV = FVector2f::ZeroVector) {
    Colour.A *= Paint.Opacity;
    return Vertices.Add(
        FSlateVertex::Make<ESlateVertexRounding::Disabled>(Paint.Geometry.GetAccumulatedRenderTransform(), FVector2f(P), UV, Colour.ToFColorSRGB()));
  }

  /** A vertex given in device pixels (already transformed and snapped). */
  SlateIndex Device(const FPaint& Paint, FVector2D P, FLinearColor Colour) {
    Colour.A *= Paint.Opacity;
    return Vertices.Add(FSlateVertex::Make<ESlateVertexRounding::Disabled>(FSlateRenderTransform(), FVector2f(P), FVector2f::ZeroVector, Colour.ToFColorSRGB()));
  }

  void Triangle(SlateIndex A, SlateIndex B, SlateIndex C) { Indices.Append({A, B, C}); }

  void GridCell(SlateIndex BottomRight, int32 Stride) {
    const SlateIndex TopRight = BottomRight - Stride;
    Triangle(TopRight - 1, TopRight, BottomRight);
    Triangle(TopRight - 1, BottomRight, BottomRight - 1);
  }

  void Draw(const FPaint& Paint, const FSlateResourceHandle& Resource = {}) {
    if (!Indices.IsEmpty()) {
      FSlateDrawElement::MakeCustomVerts(Paint.Out, Paint.Layer, Resource, Vertices, Indices, nullptr, 0, 0);
    }
    Vertices.Reset();
    Indices.Reset();
  }
};

FMesh& Mesh() {
  static thread_local FMesh Scratch;
  return Scratch;
}

FOutline Box(FVector2D Size) {
  return {{0, 0}, {Size.X, 0}, Size, {0, Size.Y}};
}

// Clip against one half-plane. Adjacent gradient strips share exact stop lines.
FOutline Clip(TConstArrayView<FVector2D> Points, FVector2D Normal, double Limit) {
  FOutline Result;
  if (Points.IsEmpty()) return Result;
  FVector2D Prev = Points.Last();
  double PrevDistance = FVector2D::DotProduct(Prev, Normal) - Limit;
  for (FVector2D P : Points) {
    const double Distance = FVector2D::DotProduct(P, Normal) - Limit;
    if ((Distance < 0 && PrevDistance > 0) || (Distance > 0 && PrevDistance < 0)) {
      Result.Add(Prev + (P - Prev) * (PrevDistance / (PrevDistance - Distance)));
    }
    if (Distance <= 0) Result.Add(P);
    Prev = P;
    PrevDistance = Distance;
  }
  return Result;
}

template <class ColourAt>
void Strip(const FPaint& Paint, TConstArrayView<FVector2D> Boundary, ColourAt Colour) {
  if (Boundary.Num() < 3) return;
  FMesh& Batch = Mesh();
  const SlateIndex First = Batch.Vertices.Num();
  for (FVector2D P : Boundary) Batch.Vertex(Paint, P, Colour(P));
  for (int32 I = 2; I < Boundary.Num(); ++I) Batch.Triangle(First, First + I - 1, First + I);
}

int32 PaintGradient(const FPaint& Paint, const FCyberlaneUiGradient& Ramp, TConstArrayView<FVector2D> Outline) {
  if (Ramp.Stops.IsEmpty()) return Paint.Layer;
  const FVector2D Size = Paint.Geometry.GetLocalSize();
  const double Angle = FMath::DegreesToRadians(Ramp.AngleDegrees);
  const FVector2D Direction(FMath::Sin(Angle), -FMath::Cos(Angle));
  const double Length = FMath::Abs(Size.X * Direction.X) + FMath::Abs(Size.Y * Direction.Y);
  if (Length <= 0) return Paint.Layer;
  const double Start = (FVector2D::DotProduct(Size, Direction) - Length) * 0.5;
  auto Band = [&](double Lo, double Hi, FLinearColor A, FLinearColor B) {
    if (Hi <= Lo || Hi <= 0 || Lo >= 1) return;
    const double Left = Start + Length * Lo;
    const double Right = Start + Length * Hi;
    auto Slice = Clip(Outline, -Direction, -Left);
    Slice = Clip(Slice, Direction, Right);
    Strip(Paint, Slice, [&](FVector2D P) {
      const float T = FMath::Clamp((FVector2D::DotProduct(P, Direction) - Left) / (Right - Left), 0., 1.);
      return FCyberlaneUiStyle::Mix(A, 1.f - T, B);
    });
  };
  const auto& Stops = Ramp.Stops;
  Band(0, Stops[0].At, Stops[0].Colour, Stops[0].Colour);
  for (int32 I = 1; I < Stops.Num(); ++I) {
    Band(Stops[I - 1].At, Stops[I].At, Stops[I - 1].Colour, Stops[I].Colour);
  }
  Band(Stops.Last().At, 1, Stops.Last().Colour, Stops.Last().Colour);
  Mesh().Draw(Paint);
  return Paint.Layer;
}

// An axis-aligned rectangle in one colour, added to the scratch mesh. Under a transform without rotation its edges
// are snapped to device pixels and it is at least one device pixel wide and high, so that a 1 px line is one whole
// pixel at every scale and never drops out between two pixels.
void Rect(const FPaint& Paint, double L, double T, double R, double B, FLinearColor Colour) {
  if (R <= L || B <= T) return;
  const FSlateRenderTransform& Transform = Paint.Geometry.GetAccumulatedRenderTransform();
  float ScaleX, ShearX, ShearY, ScaleY;
  Transform.GetMatrix().GetMatrix(ScaleX, ShearX, ShearY, ScaleY);
  if (ShearX != 0.f || ShearY != 0.f || ScaleX <= 0.f || ScaleY <= 0.f) {
    const FVector2D Corners[] = {{L, T}, {R, T}, {R, B}, {L, B}};
    Strip(Paint, Corners, [Colour](FVector2D) { return Colour; });
    return;
  }
  const FVector2D Shift(Transform.GetTranslation());
  const auto Snap = [](double Lo, double Hi, double Scale, double Offset, double& OutLo, double& OutHi) {
    OutLo = FMath::RoundToDouble(Lo * Scale + Offset);
    OutHi = FMath::Max(OutLo + 1., FMath::RoundToDouble(Hi * Scale + Offset));
  };
  double X0, X1, Y0, Y1;
  Snap(L, R, ScaleX, Shift.X, X0, X1);
  Snap(T, B, ScaleY, Shift.Y, Y0, Y1);
  FMesh& Batch = Mesh();
  const SlateIndex First = Batch.Device(Paint, {X0, Y0}, Colour);
  Batch.Device(Paint, {X1, Y0}, Colour);
  Batch.Device(Paint, {X1, Y1}, Colour);
  Batch.Device(Paint, {X0, Y1}, Colour);
  Batch.Triangle(First, First + 1, First + 2);
  Batch.Triangle(First, First + 2, First + 3);
}

void Edges(const FPaint& Paint, double Inset, double BottomThickness, FLinearColor TopColour, FLinearColor LeftColour,
           FLinearColor RightBottomColour) {
  const FVector2D Size = Paint.Geometry.GetLocalSize();
  const double R = Size.X - Inset, B = Size.Y - Inset;
  const double T = FMath::Min(B, Inset + Hairline), BottomY = FMath::Max(T, B - BottomThickness);
  Rect(Paint, Inset, Inset, R, T, TopColour);
  Rect(Paint, Inset, T, FMath::Min(R, Inset + Hairline), BottomY, LeftColour);
  Rect(Paint, FMath::Max(Inset + Hairline, R - Hairline), T, R, BottomY, RightBottomColour);
  Rect(Paint, Inset, BottomY, R, B, RightBottomColour);
  Mesh().Draw(Paint);
}

struct FArt {
  TStrongObjectPtr<UTexture2D> Texture;
  FSlateBrush Brush;
  FVector2D Size = FVector2D::ZeroVector;

  explicit FArt(const TCHAR* Path) : Texture(LoadObject<UTexture2D>(nullptr, Path, nullptr, LOAD_NoWarn | LOAD_Quiet)) {
    // The picture's own size: GetSizeX answers a placeholder's while an editor build still prepares the texture.
    if (Texture.IsValid()) Size = FVector2D(Texture->GetImportedSize());
    if (Size.X <= 0 || Size.Y <= 0) {
      UE_LOG(LogCyberlaneUI, Warning, TEXT("Cannot paint UI texture %s"), Path);
      return;
    }
    Brush.SetResourceObject(Texture.Get());
    Brush.SetImageSize(FVector2f(Size));
    Brush.DrawAs = ESlateBrushDrawType::Image;
  }
};

// The two pictures, loaded by the first call (Load at the host's start) and kept for the process.
const FArt& BezelArt() {
  static const FArt Art(TEXT("/Game/UI/Gen/bezel"));
  return Art;
}
const FArt& CreditArt() {
  static const FArt Art(TEXT("/Game/UI/Gen/credit"));
  return Art;
}

// One axis of a shadow: where its grid lines lie and how much of the blurred box covers each. The error functions
// are computed once per (length, offset, blur): a panel keeps its size from frame to frame.
struct FShadowSample {
  double Position, Coverage;
};
using FShadowAxis = TArray<FShadowSample, TInlineAllocator<32>>;
struct FShadowAxisKey {
  float Length, Offset, Sigma;
  bool operator==(const FShadowAxisKey& Other) const { return Length == Other.Length && Offset == Other.Offset && Sigma == Other.Sigma; }
  friend uint32 GetTypeHash(const FShadowAxisKey& Key) {
    return HashCombineFast(HashCombineFast(GetTypeHash(Key.Length), GetTypeHash(Key.Offset)), GetTypeHash(Key.Sigma));
  }
};

const FShadowAxis& ShadowAxis(double Length, double Offset, double Sigma) {
  constexpr int32 SamplesPerSigma = 2;
  constexpr int32 TailSigmas = 3;
  constexpr int32 MostKept = 512;
  static TMap<FShadowAxisKey, FShadowAxis> Kept;
  const FShadowAxisKey Key{float(Length), float(Offset), float(Sigma)};
  if (const FShadowAxis* Found = Kept.Find(Key)) return *Found;
  // A size that animates makes a new axis every frame; start over instead of growing without end.
  if (Kept.Num() >= MostKept) Kept.Reset();
  TArray<double, TInlineAllocator<32>> Positions = {0., Length};
  for (double Edge : {Offset, Offset + Length}) {
    for (int32 I = -TailSigmas * SamplesPerSigma; I <= TailSigmas * SamplesPerSigma; ++I) {
      Positions.AddUnique(Edge + I * Sigma / SamplesPerSigma);
    }
  }
  Positions.Sort();
  FShadowAxis& Axis = Kept.Add(Key);
  for (double P : Positions) {
    double Coverage = P >= Offset && P <= Offset + Length ? 1. : 0.;
    if (Sigma > 0.) {
      const double Scale = Sigma * FMath::Sqrt(2.);
      Coverage = 0.5 * (std::erf((P - Offset) / Scale) - std::erf((P - Offset - Length) / Scale));
    }
    Axis.Add({P, Coverage});
  }
  return Axis;
}
}  // namespace

void Load() {
  BezelArt();
  CreditArt();
}

FPaint Inset(const FPaint& Paint, const FVector2D& Offset, const FVector2D& Size, FGeometry& OutGeometry) {
  OutGeometry = Paint.Geometry.MakeChild(FVector2f(Size), FSlateLayoutTransform(FVector2f(Offset)));
  return {Paint.Out, Paint.Layer, OutGeometry, Paint.Opacity};
}

const FSlateBrush& White() {
  static const FSlateColorBrush Brush(FLinearColor::White);
  return Brush;
}

int32 Fill(const FPaint& Paint, const FLinearColor& Colour) {
  return FillRect(Paint, FVector2D::ZeroVector, FVector2D(Paint.Geometry.GetLocalSize()), Colour);
}

int32 FillRect(const FPaint& Paint, const FVector2D& Offset, const FVector2D& Size, const FLinearColor& Colour) {
  if (Colour.A <= 0.f) return Paint.Layer;
  Rect(Paint, Offset.X, Offset.Y, Offset.X + Size.X, Offset.Y + Size.Y, Colour);
  Mesh().Draw(Paint);
  return Paint.Layer;
}

int32 Outline(const FPaint& Paint, float Thickness, const FLinearColor& Colour, ESides Sides) {
  const FVector2D S(Paint.Geometry.GetLocalSize());
  const double W = FMath::Min<double>(Thickness, FMath::Min(S.X, S.Y) * 0.5);
  if (W <= 0. || Colour.A <= 0.f) return Paint.Layer;
  const bool bTop = EnumHasAnyFlags(Sides, ESides::Top), bBottom = EnumHasAnyFlags(Sides, ESides::Bottom);
  // The corners belong to the top and bottom sides, so that no pixel is covered twice by a translucent line.
  const double SideTop = bTop ? W : 0., SideBottom = bBottom ? S.Y - W : S.Y;
  if (bTop) Rect(Paint, 0, 0, S.X, W, Colour);
  if (bBottom) Rect(Paint, 0, S.Y - W, S.X, S.Y, Colour);
  if (EnumHasAnyFlags(Sides, ESides::Left)) Rect(Paint, 0, SideTop, W, SideBottom, Colour);
  if (EnumHasAnyFlags(Sides, ESides::Right)) Rect(Paint, S.X - W, SideTop, S.X, SideBottom, Colour);
  Mesh().Draw(Paint);
  return Paint.Layer;
}

int32 FocusOutline(const FPaint& Paint, float Width, float Gap, const FLinearColor& Colour) {
  const FVector2D S(Paint.Geometry.GetLocalSize());
  const double Inner = Gap, Outer = Gap + Width;
  Rect(Paint, -Outer, -Outer, S.X + Outer, -Inner, Colour);
  Rect(Paint, -Outer, S.Y + Inner, S.X + Outer, S.Y + Outer, Colour);
  Rect(Paint, -Outer, -Inner, -Inner, S.Y + Inner, Colour);
  Rect(Paint, S.X + Inner, -Inner, S.X + Outer, S.Y + Inner, Colour);
  Mesh().Draw(Paint);
  return Paint.Layer;
}

int32 Text(const FPaint& Paint, const FVector2D& Offset, const FText& Line, const FSlateFontInfo& Font, const FLinearColor& Colour) {
  FLinearColor Tint = Colour;
  Tint.A *= Paint.Opacity;
  const FVector2f Room = FVector2f(Paint.Geometry.GetLocalSize()) - FVector2f(Offset);
  FSlateDrawElement::MakeText(Paint.Out, Paint.Layer, Paint.Geometry.ToPaintGeometry(Room, FSlateLayoutTransform(FVector2f(Offset))), Line, Font,
                              ESlateDrawEffect::None, Tint);
  return Paint.Layer;
}

FVector2D TextSize(const FText& Line, const FSlateFontInfo& Font) {
  return FVector2D(FSlateApplication::Get().GetRenderer()->GetFontMeasureService()->Measure(Line, Font));
}

int32 Polygon(const FPaint& Paint, TConstArrayView<FVector2D> Points, const FLinearColor& Fill) {
  if (Points.Num() < 3) return Paint.Layer;
  FVector2D Centre = FVector2D::ZeroVector;
  double TwiceArea = 0.;
  const FVector2D Origin = Points[0];
  for (int32 I = 1; I + 1 < Points.Num(); ++I) {
    const FVector2D A = Points[I] - Origin, B = Points[I + 1] - Origin;
    const double Cross = FVector2D::CrossProduct(A, B);
    Centre += (A + B) * Cross;
    TwiceArea += Cross;
  }
  if (TwiceArea == 0.) return Paint.Layer;
  Centre = Origin + Centre / (3. * TwiceArea);
  FMesh& Batch = Mesh();
  const SlateIndex Hub = Batch.Vertex(Paint, Centre, Fill);
  SlateIndex Prev = Batch.Vertex(Paint, Points.Last(), Fill);
  for (FVector2D P : Points) {
    const SlateIndex Next = Batch.Vertex(Paint, P, Fill);
    Batch.Triangle(Hub, Prev, Next);
    Prev = Next;
  }
  Batch.Draw(Paint);
  return Paint.Layer;
}

int32 CutLine(const FPaint& Paint, float Cut, const FLinearColor& Colour) {
  const FVector2D Size = Paint.Geometry.GetLocalSize();
  const double C = FMath::Clamp<double>(Cut, 0., FMath::Min(Size.X, Size.Y));
  if (C <= 0.) return Paint.Layer;
  const double L = Size.X - C;
  const FVector2D Square[] = {{L, 0}, {Size.X, 0}, {Size.X, C}, {L, C}};
  const FVector2D Normal(1, -1);
  auto Band = Clip(Square, Normal, L);
  Band = Clip(Band, -Normal, CutBand * FMath::Sqrt(2.) - L);
  return Polygon(Paint, Band, Colour);
}

int32 CutPanel(const FPaint& Paint, const FLinearColor& Fill, const FLinearColor& Border, bool bBothCuts) {
  const FVector2D S = Paint.Geometry.GetLocalSize();
  const double C = FMath::Min<double>(PanelCut, FMath::Min(S.X, S.Y));
  FOutline Shape = {{0, 0}, {S.X - C, 0}, {S.X, C}, S};
  if (bBothCuts)
    Shape.Append({{C, S.Y}, {0, S.Y - C}});
  else
    Shape.Add({0, S.Y});
  const int32 FillLayer = Polygon(Paint, Shape, Fill);
  const auto Rim = Above(Paint, FillLayer);
  const double LowerCut = bBothCuts ? C : 0.;
  Rect(Rim, 0, 0, S.X - C, Hairline, Border);
  Rect(Rim, S.X - Hairline, C, S.X, S.Y - Hairline, Border);
  Rect(Rim, LowerCut, S.Y - Hairline, S.X, S.Y, Border);
  Rect(Rim, 0, Hairline, Hairline, FMath::Min(S.Y - Hairline, S.Y - LowerCut), Border);
  Mesh().Draw(Rim);
  return CutLine(Rim, C, Border);
}

int32 OctagonShell(const FPaint& Paint, float ShellCut) {
  const FVector2D S = Paint.Geometry.GetLocalSize();
  const double C = FMath::Clamp<double>(ShellCut, 0., FMath::Min(S.X, S.Y) * 0.5);
  const FVector2D Shape[] = {{C, 0}, {S.X - C, 0}, {S.X, C}, {S.X, S.Y - C}, {S.X - C, S.Y}, {C, S.Y}, {0, S.Y - C}, {0, C}};
  return PaintGradient(Paint, FCyberlaneUiStyle::Get().TerminalMetal, Shape);
}

int32 Gradient(const FPaint& Paint, const FCyberlaneUiGradient& Ramp) {
  return PaintGradient(Paint, Ramp, Box(Paint.Geometry.GetLocalSize()));
}

int32 TerminalEdge(const FPaint& Paint) {
  const auto& Style = FCyberlaneUiStyle::Get();
  Edges(Paint, 0, TerminalBottomThickness, Style.TerminalEdgeTop, Style.TerminalEdgeLeft, Style.TerminalEdgeDark);
  return Paint.Layer;
}

int32 Shadow(const FPaint& Paint, const FCyberlaneUiShadow& Spec) {
  const FVector2D S = Paint.Geometry.GetLocalSize();
  if (S.X <= 0 || S.Y <= 0 || Spec.Colour.A <= 0) return Paint.Layer;

  // Convolve the offset rectangle with a separable Gaussian. Include the original
  // box edges in the sampling grid so the hole is exact even for asymmetric offsets.
  constexpr double BlurToSigma = 0.5;
  constexpr int32 TailSigmas = 3;
  const double Sigma = FMath::Max(0., Spec.Blur * BlurToSigma);
  // Copies: the second lookup may start the cache over.
  const FShadowAxis X = ShadowAxis(S.X, Spec.Offset.X, Sigma);
  const FShadowAxis Y = ShadowAxis(S.Y, Spec.Offset.Y, Sigma);
  FMesh& Batch = Mesh();
  for (int32 Row = 0; Row < Y.Num(); ++Row) {
    for (int32 Col = 0; Col < X.Num(); ++Col) {
      FLinearColor Colour = Spec.Colour;
      Colour.A *= X[Col].Coverage * Y[Row].Coverage;
      const SlateIndex BR = Batch.Vertex(Paint, {X[Col].Position, Y[Row].Position}, Colour);
      if (!Row || !Col) continue;
      const double L = X[Col - 1].Position, R = X[Col].Position;
      const double T = Y[Row - 1].Position, B = Y[Row].Position;
      if (L >= 0 && R <= S.X && T >= 0 && B <= S.Y) continue;
      const double Tail = TailSigmas * Sigma;
      if (R <= Spec.Offset.X - Tail || L >= Spec.Offset.X + S.X + Tail || B <= Spec.Offset.Y - Tail || T >= Spec.Offset.Y + S.Y + Tail) continue;
      Batch.GridCell(BR, X.Num());
    }
  }
  Batch.Draw(Paint);
  return Paint.Layer;
}

int32 Bezel(const FPaint& Paint, float Width) {
  const FArt& Art = BezelArt();
  const FVector2D S = Paint.Geometry.GetLocalSize();
  if (Width <= 0 || S.X <= 0 || S.Y <= 0 || Art.Size.X <= 0 || Art.Size.Y <= 0) return Paint.Layer;
  const double U = FMath::Min(0.5, BezelSlice / Art.Size.X), V = FMath::Min(0.5, BezelSlice / Art.Size.Y);
  const double W = FMath::Min<double>(Width, FMath::Min(S.X, S.Y) * 0.5);
  const double X[] = {0, W, S.X - W, S.X}, Y[] = {0, W, S.Y - W, S.Y};
  const double Us[] = {0, U, 1 - U, 1}, Vs[] = {0, V, 1 - V, 1};
  FMesh& Batch = Mesh();
  for (int32 Row = 0; Row < UE_ARRAY_COUNT(Y); ++Row) {
    for (int32 Col = 0; Col < UE_ARRAY_COUNT(X); ++Col) {
      const SlateIndex BR = Batch.Vertex(Paint, {X[Col], Y[Row]}, FLinearColor::White, FVector2f(Us[Col], Vs[Row]));
      if (!Row || !Col || (Row == 2 && Col == 2)) continue;
      Batch.GridCell(BR, UE_ARRAY_COUNT(X));
    }
  }
  Batch.Draw(Paint, FSlateApplication::Get().GetRenderer()->GetResourceHandle(Art.Brush));
  return Paint.Layer;
}

int32 HudFrame(const FPaint& Paint, float BezelWidth) {
  const auto& Style = FCyberlaneUiStyle::Get();
  const int32 ShadowLayer = Shadow(Paint, Style.HudShadow);
  const auto Body = Above(Paint, ShadowLayer);
  const int32 BodyLayer = Gradient(Body, Style.TerminalMetal);
  const auto Border = Above(Paint, BodyLayer);
  if (BezelWidth <= 0) {
    Edges(Border, 0, Hairline, Style.AlloyEdge, Style.TerminalSeam, Style.TerminalSeam);
  }
  const auto Inset = Above(Paint, Border.Layer);
  Edges(Inset, Hairline, TerminalBottomThickness, Style.TerminalEdgeTop, Style.TerminalEdgeLeft, Style.TerminalEdgeDark);
  if (BezelWidth <= 0) return Inset.Layer;
  const auto Overlay = Above(Paint, Inset.Layer);
  return Bezel(Overlay, BezelWidth);
}

int32 KeyCap(const FPaint& Paint) {
  const auto& Style = FCyberlaneUiStyle::Get();
  const auto Shape = Box(Paint.Geometry.GetLocalSize());
  const int32 FillLayer = Polygon(Paint, Shape, Style.CVoid);
  const auto Border = Above(Paint, FillLayer);
  Edges(Border, 0, Hairline, Style.CLineStrong, Style.CLineStrong, Style.CLineStrong);
  return Border.Layer;
}

int32 PrimaryFill(const FPaint& Paint, const FLinearColor& Fill) {
  const FVector2D S = Paint.Geometry.GetLocalSize();
  const auto Bounds = Box(S);
  const FVector2D Normal(1., -1.);
  const double Outer = S.X - PrimaryLeg;
  const double Feather = PrimarySoftEdge * (PrimaryLeg / PrimaryDiagonal);
  const double Inner = Outer - Feather;
  const auto Solid = Clip(Bounds, Normal, Inner);
  Strip(Paint, Solid, [Fill](FVector2D) { return Fill; });
  const auto Cut = Clip(Bounds, Normal, Outer);
  const auto Edge = Clip(Cut, -Normal, -Inner);
  Strip(Paint, Edge, [&](FVector2D P) {
    FLinearColor Colour = Fill;
    Colour.A *= FMath::Clamp((Outer - FVector2D::DotProduct(P, Normal)) / Feather, 0., 1.);
    return Colour;
  });
  Mesh().Draw(Paint);
  return Paint.Layer;
}

int32 CreditMark(const FPaint& Paint) {
  const FArt& Art = CreditArt();
  const FVector2D S = Paint.Geometry.GetLocalSize();
  if (Art.Size.X <= 0 || Art.Size.Y <= 0 || S.X <= 0 || S.Y <= 0) return Paint.Layer;
  const FVector2f Contained(Art.Size * FMath::Min(S.X / Art.Size.X, S.Y / Art.Size.Y));
  const FVector2f Origin = (FVector2f(S) - Contained) * 0.5f;
  FLinearColor Tint = FLinearColor::White;
  Tint.A = Paint.Opacity;
  FSlateDrawElement::MakeBox(Paint.Out, Paint.Layer, Paint.Geometry.ToPaintGeometry(Contained, FSlateLayoutTransform(Origin)), &Art.Brush,
                             ESlateDrawEffect::None, Tint);
  return Paint.Layer;
}
}  // namespace CyberlaneUiBrushes
