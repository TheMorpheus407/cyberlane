// The shop's colours and paint functions (ShopPaint.h).
// Design: docs/unreal/modules/ui/shop.md. Browser reference: packages/client/src/ui/shop.css, shop-controls.css,
// shop-drawers.css, shop/editor.css (the values), ui/tokens.css (how a CSS gradient and box-shadow are laid out).
#include "ShopPaint.h"

#include "Brushes/SlateRoundedBoxBrush.h"
#include "Fonts/FontMeasure.h"
#include "Framework/Application/SlateApplication.h"
#include "Rendering/SlateRenderer.h"
#include <cmath>

namespace ShopPaint {
namespace {

FLinearColor Rgba(uint8 R, uint8 G, uint8 B, float Alpha) {
  return FLinearColor(FColor(R, G, B)).CopyWithNewOpacity(Alpha);
}

FCyberlaneUiShadow Blur(float Radius, const FLinearColor& Colour, FVector2D Offset = FVector2D::ZeroVector) {
  return {Offset, Radius, Colour};
}

FCyberlaneUiGradient Ramp(float Angle, std::initializer_list<FCyberlaneUiGradientStop> Stops) {
  FCyberlaneUiGradient Gradient;
  Gradient.AngleDegrees = Angle;
  Gradient.Stops = Stops;
  return Gradient;
}

FShopPalette MakePalette() {
  const auto Hex = &FCyberlaneUiStyle::Hex;
  const FCyberlaneUiStyle& Style = FCyberlaneUiStyle::Get();
  FShopPalette P;
  P.Rim = Hex(TEXT("#4eb8df"));
  P.RimHi = Hex(TEXT("#70daf9"));
  P.RimSoft = Rgba(102, 216, 252, 0.32f);
  P.PanelRim = Hex(TEXT("#317da8"));
  P.Line = Hex(TEXT("#265c84"));
  P.LineSoft = Rgba(48, 108, 150, 0.42f);
  P.Inset = Rgba(5, 15, 28, 0.90f);
  P.RowHover = Rgba(52, 124, 174, 0.22f);
  P.DrawerBg = Rgba(4, 14, 28, 0.74f);
  P.Frame = Ramp(148.f, {{0.f, Hex(TEXT("#7be3ff"))}, {0.38f, Hex(TEXT("#2c7ba8"))}, {0.62f, Hex(TEXT("#1d577c"))}, {1.f, Hex(TEXT("#68d6f7"))}});
  P.WindowBg = Ramp(168.f, {{0.f, Rgba(13, 37, 64, 0.96f)}, {0.52f, Rgba(7, 21, 39, 0.97f)}, {1.f, Rgba(8, 25, 46, 0.97f)}});
  P.PanelBg = Ramp(180.f, {{0.f, Rgba(10, 31, 54, 0.86f)}, {1.f, Rgba(6, 19, 36, 0.92f)}});
  P.GoldFill = Ramp(165.f, {{0.f, Hex(TEXT("#5d4c1f"))}, {0.58f, Hex(TEXT("#2c2a1f"))}, {1.f, Hex(TEXT("#473916"))}});
  P.MinusFill = Ramp(165.f, {{0.f, Hex(TEXT("#153452"))}, {1.f, Hex(TEXT("#0b1f35"))}});

  P.BackdropCentre = Rgba(4, 12, 24, 0.36f);
  P.BackdropEdge = Rgba(2, 7, 15, 0.68f);
  P.VoidBackdrop = Style.CVoid;
  P.ShellGlow = Blur(20.f, Rgba(72, 206, 255, 0.28f));
  P.ShellShadow = Blur(54.f, Rgba(0, 0, 0, 0.8f), FVector2D(0., 22.));
  P.WindowInnerGlow = Blur(36.f, Rgba(52, 186, 240, 0.16f));
  P.WindowInnerLine = Rgba(96, 214, 250, 0.34f);
  P.SearchFocusRing = Rgba(115, 218, 241, 0.35f);
  P.AccessDotOk = Blur(6.f, Style.COk);
  P.AccessDotWarn = Blur(6.f, Style.CWarn);
  P.HeroBg = Ramp(180.f, {{0.f, Hex(TEXT("#163b7a"))}, {0.16f, Hex(TEXT("#1c4c92"))}, {1.f, Hex(TEXT("#071426"))}});
  P.HeroTopShade = Ramp(180.f, {{0.f, Rgba(13, 38, 82, 0.55f)}, {1.f, Rgba(13, 38, 82, 0.f)}});
  P.HeroBottomShade = Ramp(0.f, {{0.f, Rgba(4, 12, 24, 0.9f)}, {0.6f, Rgba(5, 13, 25, 0.32f)}, {1.f, Rgba(5, 13, 25, 0.f)}});
  // The painting's top tenth fades in over the card's own blue (the browser masked the image).
  P.HeroArtFade = Ramp(180.f, {{0.f, Hex(TEXT("#1c4c92"))}, {1.f, Hex(TEXT("#1c4c92")).CopyWithNewOpacity(0.f)}});
  P.HeroInnerLine = Rgba(124, 224, 255, 0.24f);
  P.HeroGlow = Blur(14.f, Rgba(56, 188, 244, 0.14f));
  P.CaptionShadow = Blur(14.f, Rgba(2, 6, 14, 0.94f), FVector2D(0., 2.));
  P.ChassisShadow = Blur(10.f, Rgba(0, 0, 0, 0.55f), FVector2D(0., 2.));
  P.CreditsShadow = Blur(16.f, Rgba(0, 0, 0, 0.56f), FVector2D(0., 4.));
  P.CreditsPulseBuy = Blur(14.f, Rgba(255, 211, 77, 0.45f));
  P.CreditsPulseSell = Blur(14.f, Rgba(123, 224, 162, 0.45f));
  P.ChassisFill = Rgba(6, 20, 38, 0.9f);
  P.CreditsFill = Rgba(6, 18, 33, 0.92f);
  P.CreditsTopLine = Rgba(148, 191, 211, 0.34f);
  P.DeltaGainFill = Rgba(12, 38, 28, 0.94f);
  P.DeltaSpendFill = Rgba(42, 34, 14, 0.94f);

  P.PanelTopLine = Rgba(132, 212, 246, 0.28f);
  P.ScrollTrack = Rgba(4, 14, 28, 0.55f);
  P.PanelGlow = Blur(12.f, Rgba(42, 168, 224, 0.1f));
  P.PanelHead = Ramp(180.f, {{0.f, Rgba(24, 62, 96, 0.55f)}, {1.f, Rgba(10, 29, 49, 0.38f)}});
  P.BlockFill = Rgba(11, 30, 50, 0.45f);
  P.DrawerTopLine = Rgba(72, 168, 214, 0.28f);
  P.EffectFill = Rgba(8, 24, 42, 0.62f);
  P.EffectBorder = Rgba(56, 130, 174, 0.52f);
  P.EffectHeadLine = Rgba(56, 130, 174, 0.42f);
  P.TrayFill = Rgba(4, 13, 25, 0.92f);

  P.SubRowLine = Rgba(38, 88, 126, 0.22f);
  P.SubText = Hex(TEXT("#9ad8f4"));
  P.FocusFill = Rgba(115, 218, 241, 0.12f);
  P.StatHint = Hex(TEXT("#8bcbe8"));
  P.IconGlow = Blur(8.f, Rgba(82, 214, 255, 0.24f));
  P.ArtGlow = Blur(8.f, Rgba(92, 216, 255, 0.28f));
  P.PillFill = Rgba(8, 24, 42, 0.9f);
  P.PillCompactFill = Rgba(6, 19, 34, 0.84f);
  P.PillCompactBorder = Rgba(44, 100, 140, 0.72f);
  P.PillOpenFill = Rgba(16, 44, 72, 0.94f);
  P.PillGlow = Blur(8.f, Rgba(96, 214, 250, 0.22f));
  P.ChipGlow = Blur(6.f, Rgba(96, 214, 250, 0.25f));
  P.ChipSelectedFill = Rgba(24, 68, 104, 0.92f);
  P.PositiveBorder = Rgba(123, 224, 162, 0.45f);

  P.PipRing = Hex(TEXT("#487da4"));
  P.PipBlueGlow = Blur(6.f, Rgba(115, 218, 241, 0.8f));
  P.PipGoldGlow = Blur(6.f, Rgba(255, 211, 77, 0.85f));
  P.MinusBorder = Hex(TEXT("#4484ad"));
  P.MinusHoverFill = Hex(TEXT("#1a3b5a"));
  P.MinusOffFill = Rgba(7, 17, 30, 0.65f);
  P.MinusOffBorder = Rgba(42, 74, 102, 0.48f);
  P.MinusOffGlyph = Rgba(120, 148, 174, 0.34f);
  P.MinusGlow = Blur(8.f, Rgba(115, 218, 241, 0.42f));
  P.PlusGlow = Blur(8.f, Rgba(255, 206, 74, 0.3f));
  P.PlusHoverGlow = Style.GlowGold;
  P.PlusTopLine = Rgba(255, 238, 176, 0.5f);
  P.PlusHoverBorder = Hex(TEXT("#ffe899"));
  P.PlusHoverGlyph = Hex(TEXT("#fff8dc"));
  P.PlusOffFill = Rgba(8, 18, 32, 0.78f);
  P.PlusOffBorder = Rgba(52, 86, 114, 0.6f);
  P.PopFill = Rgba(5, 14, 26, 0.97f);
  P.PopShadow = Blur(18.f, Rgba(0, 0, 0, 0.72f), FVector2D(0., 6.));
  P.PopGlow = Blur(8.f, Rgba(96, 214, 250, 0.25f));
  P.FlashBuy = Rgba(255, 211, 77, 0.24f);
  P.FlashSell = Rgba(123, 224, 162, 0.22f);
  P.BadgeBuyFill = Rgba(34, 27, 10, 0.95f);
  P.BadgeSellFill = Rgba(10, 34, 24, 0.95f);

  P.InspectorFill = Rgba(5, 16, 30, 0.96f);
  P.Counterplay = Hex(TEXT("#b9d7e8"));
  P.InspectorShadow = Blur(28.f, Rgba(0, 0, 0, 0.78f), FVector2D(0., 10.));
  P.InspectorGlow = Blur(14.f, Rgba(82, 206, 252, 0.24f));

  P.ErrorBannerFill = Rgba(255, 93, 108, 0.08f);
  P.ErrorBannerHead = Hex(TEXT("#ffb3ba"));
  P.ErrorBannerList = Hex(TEXT("#ffc9ce"));
  P.ErrorListFill = Rgba(255, 93, 108, 0.1f);
  P.ErrorListInk = Hex(TEXT("#ffc0c6"));
  P.ErrorMarkFill = Rgba(255, 93, 108, 0.06f);
  P.CardErrorRing = Rgba(255, 93, 108, 0.35f);
  P.CardErrorFill = Rgba(40, 16, 22, 0.9f);
  P.EdgeDelivery = Hex(TEXT("#5aa9ff"));
  P.EdgeEffect = Hex(TEXT("#ff9b6b"));
  P.EdgeAction = Hex(TEXT("#5fd6b4"));
  P.EdgeCondition = Hex(TEXT("#b890ff"));
  P.DearestFill = Rgba(255, 211, 77, 0.1f);
  return P;
}

using FOutline = TArray<FVector2D, TInlineAllocator<24>>;

// The vertices and indices of one MakeCustomVerts call; the arrays keep their storage between paints.
struct FMesh {
  TArray<FSlateVertex> Vertices;
  TArray<SlateIndex> Indices;
};

FMesh& Mesh() {
  static FMesh Scratch;  // painting happens on the game thread only
  return Scratch;
}

void AddFan(const FPaint& Paint, TConstArrayView<FVector2D> Points, TFunctionRef<FLinearColor(FVector2D)> ColourAt) {
  if (Points.Num() < 3) return;
  FMesh& M = Mesh();
  const SlateIndex First = static_cast<SlateIndex>(M.Vertices.Num());
  const FSlateRenderTransform& Transform = Paint.Geometry.GetAccumulatedRenderTransform();
  for (const FVector2D& P : Points) {
    FLinearColor Colour = ColourAt(P);
    Colour.A *= Paint.Opacity;
    M.Vertices.Add(FSlateVertex::Make<ESlateVertexRounding::Disabled>(Transform, FVector2f(P), FVector2f::ZeroVector, Colour.ToFColorSRGB()));
  }
  for (int32 I = 2; I < Points.Num(); ++I) M.Indices.Append({First, static_cast<SlateIndex>(First + I - 1), static_cast<SlateIndex>(First + I)});
}

void Flush(const FPaint& Paint) {
  FMesh& M = Mesh();
  if (!M.Indices.IsEmpty()) {
    const FSlateResourceHandle White = FSlateApplication::Get().GetRenderer()->GetResourceHandle(*FCoreStyle::Get().GetBrush("WhiteBrush"));
    FSlateDrawElement::MakeCustomVerts(Paint.Out, Paint.Layer, White, M.Vertices, M.Indices, nullptr, 0, 0);
  }
  M.Vertices.Reset();
  M.Indices.Reset();
}

// The part of a convex outline on the inner side of a half-plane (Sutherland-Hodgman).
FOutline Clip(TConstArrayView<FVector2D> Points, FVector2D Normal, double Limit) {
  FOutline Result;
  if (Points.IsEmpty()) return Result;
  FVector2D Prev = Points.Last();
  double PrevDistance = FVector2D::DotProduct(Prev, Normal) - Limit;
  for (const FVector2D& P : Points) {
    const double Distance = FVector2D::DotProduct(P, Normal) - Limit;
    if ((Distance < 0 && PrevDistance > 0) || (Distance > 0 && PrevDistance < 0)) Result.Add(Prev + (P - Prev) * (PrevDistance / (PrevDistance - Distance)));
    if (Distance <= 0) Result.Add(P);
    Prev = P;
    PrevDistance = Distance;
  }
  return Result;
}

FOutline RoundOutline(const FSlateRect& Rect, float Radius) {
  FOutline Points;
  const double R = FMath::Min3(static_cast<double>(Radius), Rect.GetSize().X * 0.5, Rect.GetSize().Y * 0.5);
  if (R <= 0.25) {
    Points.Append({FVector2D(Rect.Left, Rect.Top), FVector2D(Rect.Right, Rect.Top), FVector2D(Rect.Right, Rect.Bottom), FVector2D(Rect.Left, Rect.Bottom)});
    return Points;
  }
  constexpr int32 Segments = 4;
  const FVector2D Centres[] = {{Rect.Left + R, Rect.Top + R}, {Rect.Right - R, Rect.Top + R}, {Rect.Right - R, Rect.Bottom - R}, {Rect.Left + R, Rect.Bottom - R}};
  for (int32 Corner = 0; Corner < 4; ++Corner) {
    for (int32 Step = 0; Step <= Segments; ++Step) {
      const double Angle = PI + HALF_PI * Corner + HALF_PI * Step / Segments;
      Points.Add(Centres[Corner] + FVector2D(FMath::Cos(Angle), FMath::Sin(Angle)) * R);
    }
  }
  return Points;
}

FPaintGeometry Place(const FPaint& Paint, const FSlateRect& Rect) {
  return Paint.Geometry.ToPaintGeometry(FVector2f(Rect.GetSize()), FSlateLayoutTransform(FVector2f(Rect.GetTopLeft())));
}

}  // namespace

FSlateRect Whole(const FGeometry& Geometry) {
  const FVector2D Size = Geometry.GetLocalSize();
  return FSlateRect(0.f, 0.f, Size.X, Size.Y);
}

void Box(const FPaint& Paint, const FSlateRect& Rect, const FLinearColor& Fill, const FLinearColor& Border, float BorderWidth, const FVector4& Radii) {
  if (Rect.GetSize().X <= 0. || Rect.GetSize().Y <= 0. || (Fill.A <= 0.f && Border.A <= 0.f)) return;
  // The element copies what it needs of the brush when it is made, so one brush serves every box.
  static FSlateRoundedBoxBrush Brush(FLinearColor::White, 0.f);
  const bool bBorder = Border.A > 0.f && BorderWidth > 0.f;
  // Without a border the outline takes the fill's colour: the engine blends fill and outline along the corner.
  FLinearColor Edge = bBorder ? Border : Fill;
  Edge.A *= Paint.Opacity;
  Brush.OutlineSettings = FSlateBrushOutlineSettings(Radii, Edge, bBorder ? BorderWidth : 0.f);
  FLinearColor Tint = Fill;
  Tint.A *= Paint.Opacity;
  FSlateDrawElement::MakeBox(Paint.Out, Paint.Layer, Place(Paint, Rect), &Brush, ESlateDrawEffect::None, Tint);
}

void Box(const FPaint& Paint, const FSlateRect& Rect, const FLinearColor& Fill, const FLinearColor& Border, float BorderWidth, float Radius) {
  Box(Paint, Rect, Fill, Border, BorderWidth, FVector4(Radius, Radius, Radius, Radius));
}

void Glow(const FPaint& Paint, const FSlateRect& Rect, const FCyberlaneUiShadow& Shadow, float Radius) {
  if (Shadow.Colour.A <= 0.f || Shadow.Blur <= 0.f) return;
  // A CSS box-shadow is the box blurred by a Gaussian of sigma = blur / 2: at the distance x outside the edge its
  // share is erfc(x / (sigma sqrt 2)) / 2. Drawn as rings of equal width, each at the share of its middle.
  constexpr float RingWidth = 1.5f;
  constexpr int32 MaxRings = 14;
  const int32 Rings = FMath::Clamp(FMath::CeilToInt32(Shadow.Blur / RingWidth), 3, MaxRings);
  const float Step = Shadow.Blur / Rings;
  const float Sigma = Shadow.Blur * 0.5f;
  const FSlateRect Base = Rect.OffsetBy(FVector2f(Shadow.Offset));
  for (int32 Ring = 0; Ring < Rings; ++Ring) {
    const float Outer = Step * (Ring + 1);
    FLinearColor Colour = Shadow.Colour;
    Colour.A *= 0.5f * std::erfc((Outer - Step * 0.5f) / (Sigma * UE_SQRT_2));
    Box(Paint, Base.ExtendBy(Outer), FLinearColor::Transparent, Colour, Step, Radius + Outer);
  }
}

void Gradient(const FPaint& Paint, const FSlateRect& Rect, const FCyberlaneUiGradient& Ramp, TConstArrayView<FVector2D> Outline) {
  if (Ramp.Stops.IsEmpty() || Outline.Num() < 3) return;
  // CSS: the gradient line runs through the box centre at the angle (0 up, 90 right); its length is
  // |W sin a| + |H cos a| (ui/tokens.md, section 2).
  const FVector2D Size = Rect.GetSize();
  const double Angle = FMath::DegreesToRadians(Ramp.AngleDegrees);
  const FVector2D Direction(FMath::Sin(Angle), -FMath::Cos(Angle));
  const double Length = FMath::Abs(Size.X * Direction.X) + FMath::Abs(Size.Y * Direction.Y);
  if (Length <= 0.) return;
  const double Start = FVector2D::DotProduct(FVector2D(Rect.GetCenter()), Direction) - Length * 0.5;
  auto Band = [&](double Lo, double Hi, const FLinearColor& A, const FLinearColor& B) {
    if (Hi <= Lo) return;
    const double Near = Start + Length * Lo;
    const double Far = Start + Length * Hi;
    FOutline Slice = Clip(Outline, -Direction, -Near);
    Slice = Clip(Slice, Direction, Far);
    AddFan(Paint, Slice, [&](FVector2D P) {
      const float T = FMath::Clamp((FVector2D::DotProduct(P, Direction) - Near) / (Far - Near), 0., 1.);
      return FCyberlaneUiStyle::Mix(B, T, A);
    });
  };
  const TArray<FCyberlaneUiGradientStop>& Stops = Ramp.Stops;
  constexpr double Beyond = 4.;  // an outline may reach past the gradient line's ends (a rotated box's corners)
  Band(-Beyond, Stops[0].At, Stops[0].Colour, Stops[0].Colour);
  for (int32 I = 1; I < Stops.Num(); ++I) Band(Stops[I - 1].At, Stops[I].At, Stops[I - 1].Colour, Stops[I].Colour);
  Band(Stops.Last().At, 1. + Beyond, Stops.Last().Colour, Stops.Last().Colour);
  Flush(Paint);
}

void Gradient(const FPaint& Paint, const FSlateRect& Rect, const FCyberlaneUiGradient& Ramp, float Radius) {
  Gradient(Paint, Rect, Ramp, RoundOutline(Rect, Radius));
}

void Radial(const FPaint& Paint, const FSlateRect& Rect, const FLinearColor& Centre, const FLinearColor& Edge) {
  // CSS `radial-gradient(ellipse at center, a, b)`: the ellipse reaches the corners. A fan of rings, each ring's
  // colour by its share of the way out.
  constexpr int32 Spokes = 32;
  constexpr int32 RingCount = 6;
  const FVector2D Middle(Rect.GetCenter());
  const FVector2D Reach = FVector2D(Rect.GetSize()) * 0.5 * UE_SQRT_2;
  FMesh& M = Mesh();
  const FSlateRenderTransform& Transform = Paint.Geometry.GetAccumulatedRenderTransform();
  for (int32 Ring = 0; Ring <= RingCount; ++Ring) {
    const float T = static_cast<float>(Ring) / RingCount;
    FLinearColor Colour = FCyberlaneUiStyle::Mix(Edge, T, Centre);
    Colour.A *= Paint.Opacity;
    for (int32 Spoke = 0; Spoke < Spokes; ++Spoke) {
      const double Angle = 2. * PI * Spoke / Spokes;
      const FVector2D P = Middle + FVector2D(FMath::Cos(Angle) * Reach.X, FMath::Sin(Angle) * Reach.Y) * T;
      const FVector2D Held(FMath::Clamp(P.X, static_cast<double>(Rect.Left), static_cast<double>(Rect.Right)),
                           FMath::Clamp(P.Y, static_cast<double>(Rect.Top), static_cast<double>(Rect.Bottom)));
      M.Vertices.Add(FSlateVertex::Make<ESlateVertexRounding::Disabled>(Transform, FVector2f(Held), FVector2f::ZeroVector, Colour.ToFColorSRGB()));
    }
  }
  for (int32 Ring = 0; Ring < RingCount; ++Ring) {
    for (int32 Spoke = 0; Spoke < Spokes; ++Spoke) {
      const SlateIndex A = static_cast<SlateIndex>(Ring * Spokes + Spoke);
      const SlateIndex B = static_cast<SlateIndex>(Ring * Spokes + (Spoke + 1) % Spokes);
      const SlateIndex C = static_cast<SlateIndex>(A + Spokes);
      const SlateIndex D = static_cast<SlateIndex>(B + Spokes);
      M.Indices.Append({A, B, D, A, D, C});
    }
  }
  Flush(Paint);
}

TArray<FVector2D, TInlineAllocator<8>> Octagon(const FSlateRect& Rect, float Cut) {
  const double L = Rect.Left, T = Rect.Top, R = Rect.Right, B = Rect.Bottom, C = Cut;
  return {{L + C, T}, {R - C, T}, {R, T + C}, {R, B - C}, {R - C, B}, {L + C, B}, {L, B - C}, {L, T + C}};
}

void Outline(const FPaint& Paint, TConstArrayView<FVector2D> Points, const FLinearColor& Colour, float Thickness) {
  if (Points.Num() < 2 || Colour.A <= 0.f) return;
  TArray<FVector2f> Line;
  Line.Reserve(Points.Num() + 1);
  for (const FVector2D& P : Points) Line.Add(FVector2f(P));
  Line.Add(FVector2f(Points[0]));
  FLinearColor Tint = Colour;
  Tint.A *= Paint.Opacity;
  FSlateDrawElement::MakeLines(Paint.Out, Paint.Layer, Paint.Geometry.ToPaintGeometry(), MoveTemp(Line), ESlateDrawEffect::None, Tint, true, Thickness);
}

void HLine(const FPaint& Paint, float X, float Y, float Length, const FLinearColor& Colour, float Thickness) {
  // Snapped to device pixels and never thinner than one: a hairline does not drop out under a scale.
  if (Length > 0.f && Colour.A > 0.f) CyberlaneUiBrushes::FillRect(Paint, FVector2D(X, Y), FVector2D(Length, Thickness), Colour);
}

void VLine(const FPaint& Paint, float X, float Y, float Length, const FLinearColor& Colour, float Thickness) {
  if (Length > 0.f && Colour.A > 0.f) CyberlaneUiBrushes::FillRect(Paint, FVector2D(X, Y), FVector2D(Thickness, Length), Colour);
}

void Dashed(const FPaint& Paint, const FSlateRect& Rect, const FLinearColor& Colour, float Dash) {
  const float Width = Rect.GetSize().X, Height = Rect.GetSize().Y;
  for (float X = 0.f; X < Width; X += Dash * 2.f) {
    const float Run = FMath::Min(Dash, Width - X);
    HLine(Paint, Rect.Left + X, Rect.Top, Run, Colour);
    HLine(Paint, Rect.Left + X, Rect.Bottom - 1.f, Run, Colour);
  }
  for (float Y = 0.f; Y < Height; Y += Dash * 2.f) {
    const float Run = FMath::Min(Dash, Height - Y);
    VLine(Paint, Rect.Left, Rect.Top + Y, Run, Colour);
    VLine(Paint, Rect.Right - 1.f, Rect.Top + Y, Run, Colour);
  }
}

void Text(const FPaint& Paint, FVector2D Position, const FString& Line, const FSlateFontInfo& Font, const FLinearColor& Colour) {
  if (Line.IsEmpty() || Colour.A <= 0.f) return;
  FLinearColor Tint = Colour;
  Tint.A *= Paint.Opacity;
  FSlateDrawElement::MakeText(Paint.Out, Paint.Layer, Paint.Geometry.ToPaintGeometry(FSlateLayoutTransform(FVector2f(Position))), Line, Font,
                              ESlateDrawEffect::None, Tint);
}

FVector2D Measure(const FString& Line, const FSlateFontInfo& Font) {
  return FVector2D(FSlateApplication::Get().GetRenderer()->GetFontMeasureService()->Measure(Line, Font));
}

void FocusRing(const FPaint& Paint, const FSlateRect& Rect, const FCyberlaneUiStyle& Style, float Inset, float Radius) {
  constexpr float RingWidth = 2.f;
  Box(Paint, Rect.ExtendBy(-Inset), FLinearColor::Transparent, Style.CAccent, RingWidth, FMath::Max(0.f, Radius - Inset));
}

}  // namespace ShopPaint

const FShopPalette& FShopPalette::Get() {
  static const FShopPalette Palette = ShopPaint::MakePalette();
  return Palette;
}
