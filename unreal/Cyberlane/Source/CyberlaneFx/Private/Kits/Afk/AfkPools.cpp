// AFK pool registrations and unit meshes from fx/afk.md, “Pools” and “AfkPools.cpp” (Fx.md §5.1).
// Browser references: afkFx/afkKit.ts, shapes.ts and shaders.ts. The four Afk shader files own
// the per-pixel masks, glyph rows, colours, timing and figure attenuation for all modes.
#include "CyberlaneFxPoolRegistry.h"

namespace {
// Clockwise seen from above. Local X is side, Y is forward and Z is height.
// Keep the same corners on the plate and the cap so both read UV.v towards forward.
const FVector2f Corners[] = {{-1.f, -1.f}, {-1.f, 1.f}, {1.f, 1.f}, {1.f, -1.f}};

void FinishQuad(FCyberlaneFxShape& Shape) {
  const int32 Base = Shape.Positions.Num() - 4;
  Shape.Triangles.Append({Base, Base + 1, Base + 2, Base, Base + 2, Base + 3});
}

FVector3f SquareCorner(FVector2f Corner, float HalfSide, float Height) {
  return FVector3f(Corner.X * HalfSide, Corner.Y * HalfSide, Height);
}

// Rail faces and cap sides each occupy a unit UV tile. The side tile starts at U = 2.
void FinishTile(FCyberlaneFxShape& Shape, float MinU, float MaxU) {
  Shape.UVs.Append({{MinU, 0.f}, {MaxU, 0.f}, {MaxU, 1.f}, {MinU, 1.f}});
  FinishQuad(Shape);
}

void AddSquare(FCyberlaneFxShape& Shape, float HalfSide, float Height) {
  for (const FVector2f Corner : Corners) {
    Shape.Positions.Add(SquareCorner(Corner, HalfSide, Height));
    Shape.UVs.Emplace((Corner.X + 1.f) * 0.5f, (Corner.Y + 1.f) * 0.5f);
  }
  FinishQuad(Shape);
}

void BuildPlate(FCyberlaneFxShape& Shape) {
  Shape = {};
  AddSquare(Shape, 1.f, 0.f);
}

void BuildRail(FCyberlaneFxShape& Shape) {
  Shape = {};
  const FVector3f Forward(0.f, 1.f, 0.f);
  const FVector3f HalfWidths[] = {{0.5f, 0.f, 0.f}, {0.f, 0.f, 0.5f}};
  for (const FVector3f HalfWidth : HalfWidths) {
    Shape.Positions.Append({-HalfWidth, Forward - HalfWidth, Forward + HalfWidth, HalfWidth});
    FinishTile(Shape, 0.f, 1.f);
  }
}

void BuildKeycap(FCyberlaneFxShape& Shape) {
  Shape = {};
  constexpr float BottomHalfSide = 0.5f;
  constexpr float TopHalfSide = 0.37f;
  constexpr float HalfHeight = 0.28f;
  static_assert(2.f * HalfHeight == 0.56f);
  for (int32 Side = 0; Side < UE_ARRAY_COUNT(Corners); ++Side) {
    const FVector2f A = Corners[Side];
    const FVector2f B = Corners[(Side + 1) % UE_ARRAY_COUNT(Corners)];
    Shape.Positions.Append({SquareCorner(A, BottomHalfSide, -HalfHeight), SquareCorner(B, BottomHalfSide, -HalfHeight),
                            SquareCorner(B, TopHalfSide, HalfHeight), SquareCorner(A, TopHalfSide, HalfHeight)});
    FinishTile(Shape, 2.f, 3.f);
  }
  // Each side has its own UV seam. The translucent top draws last.
  AddSquare(Shape, TopHalfSide, HalfHeight);
}
}  // namespace

CYBERLANE_REGISTER(FxPool, AfkPools) {
  Registry.Add(TEXT("afk:plates"), {28, 8.6f, false, TEXT("Afk/Plates"), &BuildPlate});
  Registry.Add(TEXT("afk:pixels"), {14, 6.5f, false, TEXT("Afk/Pixels"), &BuildPlate});
  Registry.Add(TEXT("afk:rails"), {30, 8.9f, false, TEXT("Afk/Rails"), &BuildRail});
  Registry.Add(TEXT("afk:keycaps"), {20, 9.0f, false, TEXT("Afk/Keycaps"), &BuildKeycap});
}
