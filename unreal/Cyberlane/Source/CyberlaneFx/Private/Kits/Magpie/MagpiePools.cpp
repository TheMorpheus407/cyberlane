// MAGPIE's unit meshes and pool registrations, from fx/magpie.md, Pools, and Fx.md §5.
// Browser references in magpieFx: magpieKit.ts, geometries.ts, scrapShader.ts, groundShader.ts, palette.ts.
// Saw.ush owns the scrap chip masks and palette bands. Gear, Jaw and Shard delegate to it.
// Ground.ush owns the road-mark modes, their timing, noise, widths and fade over figures.
#include "CyberlaneFxPoolRegistry.h"

namespace {
constexpr float ToothRootV = 0.72f;

// Keep the hash in double precision: rounding before taking the fraction changes the teeth.
double Crook(int32 Tooth, int32 Salt = 0) {
  const double Value = FMath::Sin((Tooth + 1) * 12.9898 + Salt * 78.233) * 43758.5453;
  return Value - FMath::FloorToDouble(Value);
}

struct FMagpieArc {
  double Span;
  int32 Teeth;
  double Inner;
  double Outer;
  bool bTaper = false;
  bool bInward = false;
  double Reach = 1.0;

  void operator()(FCyberlaneFxShape& Shape) const {
    constexpr int32 Steps = 3;
    const double Near = bInward ? Inner : Outer;
    const double Far = bInward ? Outer : Inner;
    const bool bTaperTail = bTaper && Span < 2.0 * UE_DOUBLE_PI;
    Shape.Positions.Reset(Teeth * (Steps * 4 + 3));
    Shape.UVs.Reset(Teeth * (Steps * 4 + 3));
    Shape.Triangles.Reset(Teeth * (Steps * 6 + 3));

    const auto FarAt = [&](double U) {
      const double Width = bTaperTail ? FMath::Min(1.0, 4.0 * U + 0.08) : 1.0;
      return Near + (Far - Near) * Width;
    };
    const auto Vertex = [&](double U, double Radius, float V, double Lift = 0.0) {
      const double Angle = (U - 0.5) * Span;
      // Unit coordinates in Unreal axes: side, forward, up. Instance scale supplies the centimetres.
      const int32 Index = Shape.Positions.Emplace(Radius * FMath::Sin(Angle), Radius * FMath::Cos(Angle), Lift);
      Shape.UVs.Emplace(U, V);
      return Index;
    };

    for (int32 K = 0; K < Teeth; ++K) {
      const double U0 = double(K) / Teeth;
      const double U1 = double(K + 1) / Teeth;
      const double Pitch = U1 - U0;
      for (int32 S = 0; S < Steps; ++S) {
        const double Ua = U0 + Pitch * S / Steps;
        const double Ub = U0 + Pitch * (S + 1) / Steps;
        const int32 A = Vertex(Ua, FarAt(Ua), 0.f);
        const int32 B = Vertex(Ub, FarAt(Ub), 0.f);
        const int32 C = Vertex(Ub, Near, ToothRootV);
        const int32 D = Vertex(Ua, Near, ToothRootV);
        Shape.Triangles.Append({A, B, C, A, C, D});
      }

      const double Depth = 0.62 + 0.38 * Crook(K);
      const double Lean = 0.62 + 0.3 * Crook(K, 1);
      const double Grow = bTaperTail ? FMath::Min(1.0, 3.0 * U0 + 0.25) : 1.0;
      const double TipRadius = Near + (Reach - Near) * Depth * Grow;
      const double Lift = 0.05 * (Crook(K, 2) - 0.5);
      const int32 Trailing = Vertex(U0 + 0.06 * Pitch, Near, ToothRootV);
      const int32 Leading = Vertex(U1 - 0.06 * Pitch, Near, ToothRootV);
      const int32 Tip = Vertex(U0 + Lean * Pitch, TipRadius, 1.f, Lift);
      Shape.Triangles.Append({Trailing, Leading, Tip});
    }
  }
};

void BuildMagpieShard(FCyberlaneFxShape& Shape) {
  const FVector2f Outline[] = {{-0.5f, 0.f}, {0.42f, 0.f}, {0.5f, 0.34f}, {0.3f, 0.42f}, {0.36f, 0.7f}, {0.12f, 1.f}, {-0.26f, 0.52f}};
  constexpr int32 Points = UE_ARRAY_COUNT(Outline);
  Shape.Positions.Reset(2 * Points);
  Shape.UVs.Reset(2 * Points);
  Shape.Triangles.Reset(2 * (Points - 2) * 3);
  for (int32 Blade = 0; Blade < 2; ++Blade) {
    const int32 Base = Shape.Positions.Num();
    for (const FVector2f& Point : Outline) {
      const float Across = Point.X;
      const float Along = Point.Y;
      const float Side = Blade == 0 ? Across : 0.f;
      const float Height = Blade == 0 ? 0.f : Across + 0.18f * (Along - 0.4f);
      Shape.Positions.Emplace(Side, Along, Height);
      Shape.UVs.Emplace(Along, Across + 0.5f);
    }
    for (int32 I = 1; I + 1 < Points; ++I) {
      Shape.Triangles.Append({Base, Base + I, Base + I + 1});
    }
  }
}

void BuildMagpieGround(FCyberlaneFxShape& Shape) {
  Shape.Positions = {{-1.f, 1.f, 0.f}, {1.f, 1.f, 0.f}, {1.f, -1.f, 0.f}, {-1.f, -1.f, 0.f}};
  Shape.UVs = {{0.f, 0.f}, {1.f, 0.f}, {1.f, 1.f}, {0.f, 1.f}};
  Shape.Triangles = {0, 1, 2, 0, 2, 3};
}
}  // namespace

CYBERLANE_REGISTER(FxPool, MagpiePools) {
  constexpr int32 SawCount = 14, GearCount = 16, JawCount = 6, ShardCount = 28, GroundCount = 14;
  static_assert(SawCount + GearCount + JawCount + ShardCount + GroundCount == 78);
  Registry.Add(TEXT("magpie:saw"), {SawCount, 8.7f, false, TEXT("Magpie/Saw"), FMagpieArc{1.15 * UE_DOUBLE_PI, 13, 0.6, 0.84, true}});
  Registry.Add(TEXT("magpie:gear"), {GearCount, 8.9f, false, TEXT("Magpie/Gear"), FMagpieArc{2 * UE_DOUBLE_PI, 16, 0.72, 0.86}});
  Registry.Add(TEXT("magpie:jaw"), {JawCount, 8.6f, false, TEXT("Magpie/Jaw"), FMagpieArc{0.94 * UE_DOUBLE_PI, 7, 0.84, 1, false, true, 0.5}});
  Registry.Add(TEXT("magpie:shard"), {ShardCount, 8.8f, false, TEXT("Magpie/Shard"), &BuildMagpieShard});
  Registry.Add(TEXT("magpie:ground"), {GroundCount, 6.45f, false, TEXT("Magpie/Ground"), &BuildMagpieGround});
}
