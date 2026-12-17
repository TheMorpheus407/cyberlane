// The pools that exist in every match: `shared:arcLines` (OMA draws with it), `shared:cornerBrackets` (HALO) and the
// eleven particle pools of the shared effects. docs/unreal/modules/Fx.md, section 5; fx/shared.md, "Shapes.{h,cpp}
// and the manager's sixteen pools", "The shared shaders" and "The shared particles".
// Browser reference: sudoFx/sudoFxManager.ts:98-135, sudoFx/geometries.ts:404-429, vfxShaders.ts.
#include "CyberlaneFxPoolRegistry.h"
#include "Runtime/Shapes.h"

namespace CyberlaneFxSharedPools {

void ArcLines(FCyberlaneFxShape& Shape) {
  CyberlaneFxShapes::Crescent(Shape, 1.25f * UE_PI, 0.94f, 1.0f, 48, 2);
}

// One bar of a bracket: from a corner along the square's edge, UV.x 0.2 at the corner and 0.8 at the far end.
void AddBracketBar(FCyberlaneFxShape& Shape, const FVector3f& Corner, const FVector3f& Along) {
  constexpr float Arm = 0.42f;
  constexpr float Thickness = 0.07f;
  const FVector3f End = Corner + Along * Arm;
  const FVector3f Half = FVector3f(-Along.Z, 0.f, Along.X) * (Thickness / 2.f);
  const int32 First = Shape.Positions.Num();
  Shape.Positions.Append({Corner - Half, End - Half, End + Half, Corner + Half});
  Shape.UVs.Append({FVector2f(0.2f, 0.f), FVector2f(0.8f, 0.f), FVector2f(0.8f, 1.f), FVector2f(0.2f, 1.f)});
  Shape.Triangles.Append({First, First + 1, First + 2, First, First + 2, First + 3});
}

// Corner brackets (geometries.ts:404-429): an upright square of half size 1 (the sheet's local XY plane is X/Z
// here), two bars at each corner running towards the neighbouring corners.
void CornerBrackets(FCyberlaneFxShape& Shape) {
  for (float Side : {-1.f, 1.f}) {
    for (float Up : {-1.f, 1.f}) {
      const FVector3f Corner(Side, 0.f, Up);
      AddBracketBar(Shape, Corner, FVector3f(-Side, 0.f, 0.f));
      AddBracketBar(Shape, Corner, FVector3f(0.f, 0.f, -Up));
    }
  }
}

// The particle quad: upright, from -1 to 1 on the shape's side (X) and up (Z), so that a billboard of it faces the
// camera (MeshPools turns a shape's X/Z plane to the camera) and p = UV x 2 - 1 has p.y up. A piece that lies on the
// road is this quad pitched a quarter turn (Shared/Particles.h).
void ParticleQuad(FCyberlaneFxShape& Shape) {
  Shape.Positions = {FVector3f(-1.f, 0.f, -1.f), FVector3f(1.f, 0.f, -1.f), FVector3f(1.f, 0.f, 1.f), FVector3f(-1.f, 0.f, 1.f)};
  Shape.UVs = {FVector2f(0.f, 0.f), FVector2f(1.f, 0.f), FVector2f(1.f, 1.f), FVector2f(0.f, 1.f)};
  Shape.Triangles = {0, 1, 2, 0, 2, 3};
}

// The browser had one capacity of 640 pieces for all shapes together; a count per shape is free (the sheet).
constexpr int32 PiecesPerShape = 128;
constexpr float ParticleOrder = 7.f;
const TCHAR* const ParticleShapes[] = {
    TEXT("Ring"), TEXT("Shards"), TEXT("Streak"), TEXT("Column"), TEXT("Diamond"), TEXT("Splinters"),
    TEXT("GearFlakes"), TEXT("ChargeGlow"), TEXT("Smoke"), TEXT("Glow"), TEXT("Pressure"),
};
}  // namespace CyberlaneFxSharedPools

CYBERLANE_REGISTER(FxPool, SharedPools) {
  using namespace CyberlaneFxSharedPools;
  Registry.Add(TEXT("shared:arcLines"), {24, 8.72f, false, TEXT("Shared/ArcLines"), &ArcLines});
  Registry.Add(TEXT("shared:cornerBrackets"), {6, 9.0f, false, TEXT("Shared/CornerBrackets"), &CornerBrackets});
  for (const TCHAR* Shape : ParticleShapes) {
    Registry.Add(FName(*FString::Printf(TEXT("shared:particle%s"), Shape)),
                 {PiecesPerShape, ParticleOrder, false, FString::Printf(TEXT("Shared/Particle%s"), Shape), &ParticleQuad});
  }
}
