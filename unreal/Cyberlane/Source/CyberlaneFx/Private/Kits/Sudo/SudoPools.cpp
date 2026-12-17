// SUDO's sixteen pools: their unit shapes, counts, draw orders and shader files.
// docs/unreal/modules/fx/sudo.md, "Pools" and "Unit shapes"; Fx.md 5.1 and 5.3.
// Browser reference: sudoFx/sudoFxManager.ts:98-135 (the pools), sudoFx/geometries.ts:1-615 (the shapes).
// A shape is written in the sheet's axes (x to its right, y up, z forward) and turned into the pools' axes (side X,
// forward Y, up Z) in one place, Vertex. A shape's size in the world is its instance's scale; what an instance
// looks like is its pool's shader file (six texts for the sixteen: Shaders/Sudo/).
// Fixed: counts, draw orders, every shape's formula and segment counts.
#include "CyberlaneFxPoolRegistry.h"
#include "Runtime/Shapes.h"

namespace SudoPools {
using FShape = FCyberlaneFxShape;

// Map the sheet's (right, up, forward) into Unreal local axes at the vertex boundary.
void Vertex(FShape& Shape, FVector3f Position, float U, float V) {
  Shape.Positions.Emplace(Position.X, Position.Z, Position.Y);
  Shape.UVs.Emplace(U, V);
}

void Quad(FShape& Shape, int32 A, int32 B, int32 C, int32 D) {
  Shape.Triangles.Append({A, B, C, A, C, D});
}

// Each new column joins the previous column, within this surface only.
template <typename Sample>
void Surface(FShape& Shape, int32 Along, int32 Across, Sample Write, bool Reverse = false) {
  for (int32 I = 0; I <= Along; ++I) {
    for (int32 J = 0; J <= Across; ++J) {
      Write(float(I) / Along, float(J) / Across);
      if (I && J) {
        const int32 C = Shape.Positions.Num() - 1;
        const int32 B = C - 1;
        const int32 D = C - Across - 1;
        Quad(Shape, D - 1, Reverse ? D : B, C, Reverse ? B : D);
      }
    }
  }
}

// sin(pi s) for s in 0..1, exactly 0 at the tip: the shapes raise it to fractional powers.
float Arch(float S) {
  return S == 1.f ? 0.f : FMath::Sin(UE_PI * S);
}

FVector3f Radial(float Angle, float R, float Y) {
  return FVector3f(FMath::Cos(Angle) * R, Y, FMath::Sin(Angle) * R);
}

auto Crescent(float Arc, float Inner, int32 Segs, int32 Rings) {
  return [=](FShape& Shape) {
    CyberlaneFxShapes::Crescent(Shape, Arc, Inner, 1.f, Segs, Rings);
  };
}

// Evaluate a strand once per section. V always runs from its inner to its outer edge.
template <typename Sample>
void Ribbon(FShape& Shape, int32 Segments, Sample Edges) {
  const int32 Base = Shape.Positions.Num();
  for (int32 I = 0; I <= Segments; ++I) {
    const float S = float(I) / Segments;
    FVector3f Left, Right;
    Edges(S, Left, Right);
    Vertex(Shape, Left, S, 0.f);
    Vertex(Shape, Right, S, 1.f);
    if (I) {
      const int32 Next = Base + 2 * I;
      Quad(Shape, Next - 2, Next - 1, Next + 1, Next);
    }
  }
}

void Spiral(FShape& Shape) {
  Ribbon(Shape, 60, [](float S, FVector3f& Left, FVector3f& Right) {
    const float A = 2.f * UE_PI * 1.05f * S;
    const float R = 0.68f + 0.44f * FMath::Sin(0.88f * UE_PI * S) + 0.10f * FMath::Sin(2.f * UE_PI * S);
    const FVector3f Center = Radial(A, R, 0.08f + 0.87f * S + 0.14f * Arch(S));
    const float W = 0.38f * FMath::Max(0.04f, FMath::Pow(Arch(S), 0.52f));
    const FVector3f Offset = Radial(A, 0.82f * W, 0.2736f * W);
    Left = Center - Offset;
    Right = Center + Offset;
  });
}

void Spinner(FShape& Shape) {
  constexpr float Bottom = -0.0425f;
  constexpr float Top = 0.0425f;
  constexpr float HalfArc = UE_PI / 8.f * 0.78f;
  constexpr float Inner = 0.56f;
  for (int32 K = 0; K < 8; ++K) {
    const auto Angle = [K](float F) {
      return K * UE_PI / 4.f + (2.f * F - 1.f) * HalfArc;
    };
    for (const float Height : {Bottom, Top}) {
      Surface(
          Shape, 4, 1, [&](float F, float V) { Vertex(Shape, Radial(Angle(F), FMath::Lerp(Inner, 1.f, V), Height), K + F * 0.998f + 0.001f, V); },
          Height < 0.f);
    }
    Surface(
        Shape, 4, 1, [&](float F, float V) { Vertex(Shape, Radial(Angle(F), 1.f, FMath::Lerp(Bottom, Top, V)), K + F * 0.998f + 0.001f, 1.f); },
        true);
    for (const float End : {0.f, 1.f}) {
      Surface(
          Shape, 1, 1,
          [&](float H, float V) {
            Vertex(Shape, Radial(Angle(End), FMath::Lerp(Inner, 1.f, V), FMath::Lerp(Bottom, Top, H)), K + (End == 0.f ? 0.002f : 0.998f), V);
          },
          End == 1.f);
    }
  }
}

void Starburst(FShape& Shape) {
  constexpr float Lengths[] = {
      1.85f, 0.92f, 1.48f, 0.78f, 1.92f, 1.05f, 1.62f, 0.76f, 1.78f, 0.96f, 1.44f, 0.84f, 1.88f, 1.02f, 1.54f, 0.80f, 1.72f, 0.98f,
  };
  constexpr float HalfWidths[UE_ARRAY_COUNT(Lengths)] = {0.056f, 0.036f, 0.048f, 0.032f, 0.060f, 0.038f, 0.050f, 0.032f, 0.054f,
                                                         0.036f, 0.046f, 0.034f, 0.058f, 0.038f, 0.048f, 0.032f, 0.052f, 0.036f};
  for (int32 I = 0; I < UE_ARRAY_COUNT(Lengths); ++I) {
    const float A = I / 18.f * 2.f * UE_PI + (FMath::Frac(I * 1.618f) - 0.5f) * 0.16f;
    const FVector3f U = Radial(A, 1.f, FMath::Sin(2.f * A + 0.7f * I) * 0.34f).GetSafeNormal();
    const FVector3f T = FVector3f(-U.Z, 0.25f, U.X).GetSafeNormal();
    const FVector3f Tip = U * Lengths[I];
    for (const FVector3f B : {T * HalfWidths[I], FVector3f::CrossProduct(U, T) * HalfWidths[I] * 0.75f}) {
      const int32 Base = Shape.Positions.Num();
      Vertex(Shape, FVector3f::ZeroVector, 0.f, 0.5f);
      Vertex(Shape, Tip * 0.24f - B, 0.24f, 0.f);
      Vertex(Shape, Tip, 1.f, 0.5f);
      Vertex(Shape, Tip * 0.24f + B, 0.24f, 1.f);
      Quad(Shape, Base, Base + 1, Base + 2, Base + 3);
    }
  }
}

void Dome(FShape& Shape) {
  // Duplicate the UV seam and pole for interpolation, with one triangle per polar cell.
  constexpr int32 Around = 40;
  constexpr int32 Down = 18;
  const int32 Base = Shape.Positions.Num();
  for (int32 J = 0; J <= Down; ++J) {
    const float Polar = float(J) / Down * 0.52f * UE_PI;
    for (int32 I = 0; I <= Around; ++I) {
      const float U = float(I) / Around;
      const float A = (I == Around ? 0.f : U) * 2.f * UE_PI;
      const float R = FMath::Sin(Polar);
      Vertex(Shape, {-R * FMath::Cos(A), FMath::Cos(Polar), R * FMath::Sin(A)}, U + (J == 0 ? 0.5f / Around : 0.f), 1.f - float(J) / Down);
      if (I && J) {
        const int32 C = Base + J * (Around + 1) + I;
        const int32 B = C - Around - 1;
        if (J == 1) {
          Shape.Triangles.Append({B - 1, C - 1, C});
        } else {
          Quad(Shape, B - 1, C - 1, C, B);
        }
      }
    }
  }
}

void Column(FShape& Shape) {
  CyberlaneFxShapes::Cylinder(Shape, 0.86f, 36, 8);
}

void DomeArc(FShape& Shape) {
  Ribbon(Shape, 56, [](float S, FVector3f& Left, FVector3f& Right) {
    const float A = (S - 0.5f) * 1.15f * UE_PI;
    const float Rise = FMath::Pow(Arch(S), 0.8f);
    const float Half = 0.2f * FMath::Max(0.03f, FMath::Pow(Arch(S), 0.6f));
    const FVector3f Out(FMath::Sin(A), 0.f, FMath::Cos(A));
    constexpr float Foot = 0.04f;
    constexpr float Crown = 1.04f;
    const FVector3f Center = Out + FVector3f(0.f, FMath::Lerp(Foot, Crown, Rise), 0.f);
    const FVector3f Offset = (Out * (0.9f - 0.5f * Rise) + FVector3f(0.f, 0.35f + 0.6f * Rise, 0.f)) * Half;
    Left = Center - Offset;
    Right = Center + Offset;
  });
}

void FanBlade(FShape& Shape) {
  Ribbon(Shape, 44, [](float S, FVector3f& Left, FVector3f& Right) {
    const float R = 0.12f + 0.8f * FMath::Pow(S, 0.55f);
    const float Q = FMath::Clamp((S - 0.22f) / 0.78f, 0.f, 1.f);
    const float A = UE_PI / 6.f * (-0.84f + 1.66f * Q * Q * (3.f - 2.f * Q));
    const float W = 0.24f * FMath::Max(0.04f, FMath::Pow(Arch(S), 0.6f)) * (0.3f + 0.7f * FMath::Sin(FMath::Min(1.f, 1.25f * S) * UE_PI / 2.f));
    const FVector3f Center(FMath::Sin(A) * R, 0.12f * Arch(S), FMath::Cos(A) * R);
    const FVector3f Offset = FVector3f(FMath::Sin(A), 0.25f, FMath::Cos(A)) * W;
    Left = Center - Offset;
    Right = Center + Offset;
  });
}

void CornerBrackets(FShape& Shape) {
  for (const float X : {-1.f, 1.f}) {
    for (const float Y : {-1.f, 1.f}) {
      for (const FVector3f Dir : {FVector3f(-X, 0.f, 0.f), FVector3f(0.f, -Y, 0.f)}) {
        Surface(Shape, 1, 1, [&](float U, float V) {
          const FVector3f Offset = FVector3f(-Dir.Y, Dir.X, 0.f) * (0.07f * (V - 0.5f));
          Vertex(Shape, FVector3f(X, Y, 0.f) + Dir * (0.42f * U) + Offset, FMath::Lerp(0.2f, 0.8f, U), V);
        });
      }
    }
  }
}

void Lance(FShape& Shape) {
  for (const FVector3f Axis : {FVector3f(1.f, 0.f, 0.f), FVector3f(0.f, 1.f, 0.f)}) {
    Ribbon(Shape, 14, [&](float S, FVector3f& Left, FVector3f& Right) {
      const float Half = 0.5f * (0.12f + 0.88f * FMath::Pow(S, 1.4f)) * FMath::Min(1.f, 9.f * (1.f - S));
      const FVector3f Center(0.f, 0.f, S);
      Left = Center - Axis * Half;
      Right = Center + Axis * Half;
    });
  }
}

void Helix(FShape& Shape) {
  for (int32 H = 0; H < 2; ++H) {
    Ribbon(Shape, 48, [&](float S, FVector3f& Left, FVector3f& Right) {
      const float Env = FMath::Pow(Arch(S), 0.55f);
      const float R = 0.52f * (0.28f + 0.72f * Env);
      const float A = 2.f * UE_PI * 2.6f * S * (H ? -1.f : 1.f) + H * UE_PI;
      const float W = 0.16f * (0.35f + 0.65f * Env);
      const FVector3f Center(FMath::Cos(A) * R, FMath::Sin(A) * R * 0.72f, S);
      const FVector3f Offset(0.85f * FMath::Cos(A) * W, 0.26f * W, 0.f);
      Left = Center - Offset;
      Right = Center + Offset;
    });
  }
}

void Whip(FShape& Shape) {
  struct FWhipStrand {
    float Dx, Dy, Width;
  };
  constexpr FWhipStrand Strands[] = {{0.f, 0.f, 0.42f}, {0.26f, 0.18f, 0.26f}};
  for (const FWhipStrand& Strand : Strands) {
    Ribbon(Shape, 44, [&](float S, FVector3f& Left, FVector3f& Right) {
      const float Bow = Arch(S);
      const float Rise = FMath::Pow(Bow, 0.78f);
      const float Z = S - 0.24f * FMath::Sin(2.f * UE_PI * S) * (1.f - S);
      const float X = 1.06f * Rise + Strand.Dx * Bow;
      constexpr float Launch = 1.02f;
      constexpr float Landing = 0.14f;
      constexpr float ArchHeight = 3.15f;
      const float Y = FMath::Lerp(Launch, Landing, S) + ArchHeight * Rise + Strand.Dy * Bow;
      const float W = Strand.Width * FMath::Max(0.06f, FMath::Pow(Bow, 0.44f) * (0.48f + 0.62f * S));
      Left = FVector3f(X - W, Y, Z);
      Right = FVector3f(X + W, Y + 0.22f * W, Z);
    });
  }
}

void DashRibbons(FShape& Shape) {
  constexpr struct {
    float Side, ArchX, ArchY, Z0, Z1, Y0, Y1, Width;
  } Strands[] = {{1.f, 1.05f, 0.62f, -0.12f, 0.9f, 0.9f, 1.05f, 0.44f},
                 {-1.f, -0.72f, 0.16f, -0.06f, 0.9f, 0.5f, 0.66f, 0.34f},
                 {1.f, 1.42f, 0.5f, -0.3f, 0.72f, 0.86f, 1.0f, 0.1f}};
  for (const auto& Strand : Strands) {
    Ribbon(Shape, 38, [&](float S, FVector3f& Left, FVector3f& Right) {
      const float Bow = Arch(S);
      const float X = Strand.ArchX * FMath::Pow(Bow, 0.78f) * (1.f - 0.42f * S);
      const float Y = FMath::Lerp(Strand.Y0, Strand.Y1, S) + Strand.ArchY * Bow * (1.f - 0.30f * S);
      const FVector3f Center(X, Y, FMath::Lerp(Strand.Z0, Strand.Z1, S));
      const float W = Strand.Width * FMath::Max(0.05f, FMath::Pow(Bow, 0.48f) * (0.42f + 0.68f * S));
      const FVector3f Offset(0.88f * Strand.Side * W, 0.2016f * W, 0.f);
      Left = Center - Offset;
      Right = Center + Offset;
    });
  }
}

void Seal(FShape& Shape) {
  CyberlaneFxShapes::Plane(Shape, 2.f, 2.f);
}
}  // namespace SudoPools

CYBERLANE_REGISTER(FxPool, SudoPools) {
  using namespace SudoPools;
  Registry.Add(TEXT("sudo:seals"), {16, 6.45f, true, TEXT("Sudo/Seals"), Seal});
  Registry.Add(TEXT("sudo:slashes"), {30, 8.7f, false, TEXT("Sudo/Slashes"), Crescent(1.54f * UE_PI, 0.22f, 56, 7)});
  Registry.Add(TEXT("sudo:wisps"), {16, 8.7f, false, TEXT("Sudo/Wisps"), Crescent(0.62f * UE_PI, 0.86f, 32, 2)});
  Registry.Add(TEXT("sudo:arcLines"), {24, 8.72f, false, TEXT("Sudo/ArcLines"), Crescent(1.25f * UE_PI, 0.94f, 48, 2)});
  Registry.Add(TEXT("sudo:fanBlades"), {10, 8.75f, false, TEXT("Sudo/FanBlades"), FanBlade});
  Registry.Add(TEXT("sudo:spirals"), {22, 8.8f, false, TEXT("Sudo/Spirals"), Spiral});
  Registry.Add(TEXT("sudo:domeArcs"), {14, 8.8f, false, TEXT("Sudo/DomeArcs"), DomeArc});
  Registry.Add(TEXT("sudo:dashRibbons"), {8, 8.85f, false, TEXT("Sudo/DashRibbons"), DashRibbons});
  Registry.Add(TEXT("sudo:whips"), {6, 8.88f, false, TEXT("Sudo/Whips"), Whip});
  Registry.Add(TEXT("sudo:helices"), {10, 8.98f, false, TEXT("Sudo/Helices"), Helix});
  Registry.Add(TEXT("sudo:domes"), {10, 8.3f, false, TEXT("Sudo/Domes"), Dome});
  Registry.Add(TEXT("sudo:columns"), {12, 8.5f, false, TEXT("Sudo/Columns"), Column});
  Registry.Add(TEXT("sudo:spinners"), {30, 8.9f, false, TEXT("Sudo/Spinners"), Spinner});
  Registry.Add(TEXT("sudo:lances"), {12, 8.96f, false, TEXT("Sudo/Lances"), Lance});
  Registry.Add(TEXT("sudo:cornerBrackets"), {6, 9.0f, false, TEXT("Sudo/CornerBrackets"), CornerBrackets});
  Registry.Add(TEXT("sudo:starbursts"), {24, 9.05f, false, TEXT("Sudo/Starbursts"), Starburst});
}
